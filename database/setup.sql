-- Public Space Occupancy Counter: database setup
-- Run this once in Supabase: SQL Editor > New query > paste everything > Run.
-- The result shows your DEVICE_KEY. Copy it into firmware/occupancy_counter/secrets.h.
-- Running it again keeps your data but creates a NEW device key.

-- 1. Tables --------------------------------------------------------------

create table if not exists public.rooms (
  id            text primary key,
  name          text not null,
  capacity      integer not null check (capacity > 0),
  current_count integer not null default 0 check (current_count >= 0),
  last_seen     timestamptz
);

create table if not exists public.crossings (
  id          bigint generated always as identity primary key,
  room_id     text not null references public.rooms (id),
  event_id    text not null unique,          -- stops a retried upload being saved twice
  direction   text not null check (direction in ('IN', 'OUT', 'RESET')),
  count_after integer not null check (count_after >= 0),
  crossed_at  timestamptz not null default now()
);

create index if not exists crossings_room_time
  on public.crossings (room_id, crossed_at desc, id desc);

-- The device key is kept out of the public schema, and only its hash is saved.
create schema if not exists private;
revoke all on schema private from public;

create table if not exists private.device_keys (
  room_id  text primary key references public.rooms (id),
  key_hash text not null
);

-- 2. Your room: change the name and capacity here ------------------------

insert into public.rooms (id, name, capacity)
values ('main', 'Study Room', 20)
on conflict (id) do update set name = excluded.name, capacity = excluded.capacity;

-- 3. Security: anyone may read, nobody may write directly ----------------

alter table public.rooms     enable row level security;
alter table public.crossings enable row level security;
alter table private.device_keys enable row level security;

drop policy if exists "Anyone can read rooms" on public.rooms;
create policy "Anyone can read rooms" on public.rooms for select to anon using (true);

drop policy if exists "Anyone can read crossings" on public.crossings;
create policy "Anyone can read crossings" on public.crossings for select to anon using (true);

revoke all on public.rooms, public.crossings from anon;
grant select on public.rooms, public.crossings to anon;

-- 4. Functions the ESP32 calls (both need the device key) ----------------

create or replace function private.check_key(p_room text, p_key text)
returns void language plpgsql security definer set search_path = '' as $$
begin
  if not exists (
    select 1 from private.device_keys
    where room_id = p_room
      and key_hash = encode(sha256(convert_to(p_key, 'UTF8')), 'hex')
  ) then
    raise exception 'Wrong room or device key' using errcode = '42501';
  end if;
end $$;

create or replace function public.log_crossing(
  p_room text, p_key text, p_event_id text,
  p_direction text, p_count integer, p_seconds_ago integer default 0)
returns void language plpgsql security definer set search_path = '' as $$
begin
  perform private.check_key(p_room, p_key);

  insert into public.crossings (room_id, event_id, direction, count_after, crossed_at)
  values (p_room, p_event_id, p_direction, p_count,
          now() - make_interval(secs => least(greatest(p_seconds_ago, 0), 86400)))
  on conflict (event_id) do nothing;

  update public.rooms set current_count = p_count, last_seen = now() where id = p_room;
end $$;

-- Sent every 30 seconds so the dashboard knows the device is on.
-- Returns the room capacity, so capacity is only ever set in one place.
create or replace function public.heartbeat(p_room text, p_key text, p_count integer)
returns integer language plpgsql security definer set search_path = '' as $$
declare v_capacity integer;
begin
  perform private.check_key(p_room, p_key);
  update public.rooms set current_count = p_count, last_seen = now()
  where id = p_room returning capacity into v_capacity;
  return v_capacity;
end $$;

-- 5. Analytics the dashboard calls ---------------------------------------

-- Entries, exits and the highest headcount for each hour of one day.
create or replace function public.hourly_summary(p_room text, p_day date)
returns table (hour integer, entries bigint, exits bigint, peak integer)
language sql stable set search_path = '' as $$
  with hours as (
    select h, (p_day + make_interval(hours => h)) at time zone 'Asia/Kuala_Lumpur' as starts
    from generate_series(0, 23) as h
  )
  select hours.h,
         count(*) filter (where c.direction = 'IN'),
         count(*) filter (where c.direction = 'OUT'),
         greatest(
           coalesce(max(c.count_after), 0),
           -- people already inside when the hour began
           coalesce((select b.count_after from public.crossings b
                     where b.room_id = p_room and b.crossed_at < hours.starts
                     order by b.crossed_at desc, b.id desc limit 1), 0))
  from hours
  left join public.crossings c
    on c.room_id = p_room
   and c.crossed_at >= hours.starts
   and c.crossed_at < hours.starts + interval '1 hour'
  where hours.starts <= now()
  group by hours.h, hours.starts
  order by hours.h
$$;

-- Average of the hourly peaks over the last days that have data.
create or replace function public.busy_hours(p_room text, p_days integer default 7)
returns table (hour integer, avg_peak numeric, days bigint)
language sql stable set search_path = '' as $$
  with days as (
    select distinct (crossed_at at time zone 'Asia/Kuala_Lumpur')::date as d
    from public.crossings
    where room_id = p_room
      and direction <> 'RESET'
      and crossed_at > now() - make_interval(days => least(greatest(p_days, 1), 31))
  )
  select s.hour, round(avg(s.peak), 1), count(*)
  from days cross join lateral public.hourly_summary(p_room, days.d) as s
  group by s.hour
  order by s.hour
$$;

revoke all on function private.check_key(text, text) from public;
revoke all on function public.log_crossing(text, text, text, text, integer, integer) from public;
revoke all on function public.heartbeat(text, text, integer) from public;
revoke all on function public.hourly_summary(text, date) from public;
revoke all on function public.busy_hours(text, integer) from public;
grant execute on function public.log_crossing(text, text, text, text, integer, integer) to anon;
grant execute on function public.heartbeat(text, text, integer) to anon;
grant execute on function public.hourly_summary(text, date) to anon;
grant execute on function public.busy_hours(text, integer) to anon;

-- 6. Create the device key. COPY THE RESULT: it is shown only this once ---

with new_key as (
  select replace(gen_random_uuid()::text, '-', '') as k
), saved as (
  insert into private.device_keys (room_id, key_hash)
  select 'main', encode(sha256(convert_to(k, 'UTF8')), 'hex') from new_key
  on conflict (room_id) do update set key_hash = excluded.key_hash
  returning 1
)
select k as "DEVICE_KEY (copy into secrets.h)" from new_key, saved;

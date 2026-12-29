// Your Supabase project. Both values are safe to publish: the database only
// allows reading with this key. NEVER put the device key or a secret key here.
window.OCCUPANCY_CONFIG = {
  url: "",            // e.g. "https://abcdefgh.supabase.co"
  key: "",            // the publishable key, starts with "sb_publishable_"
  room: "main",       // must match the room id in database/setup.sql
  busyPercent: 60     // keep the same as BUSY_PERCENT in the ESP32 sketch
};

// Your Supabase project. Both values are safe to publish: the database only
// allows reading with this key. NEVER put the device key or a secret key here.
window.OCCUPANCY_CONFIG = {
  url: "https://kxxyhhcizabivydcdwbj.supabase.co",
  key: "sb_publishable_9UAyBPWDjggsee3bjGRg5A_s6vfE6RV",
  room: "main",       // must match the room id in database/setup.sql
  busyPercent: 60     // keep the same as BUSY_PERCENT in the ESP32 sketch
};

# Hardware Bring-Up & Verification TODO

Check all the special pin behaviour:

- watchdog resets etc. work properly
- powersave behaviour (i.e. MM_WAKE/MM_BUSY), incl remote wakeup
- definitely issues around suspend/resume when whole system is going down
- does not seem to toggle reset when a probe fails
  (or in advance of a probe)

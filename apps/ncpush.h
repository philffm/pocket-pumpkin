// ncpush.h: send what changed in Date Book and Address Book to Nextcloud right away, without a full sync.
// Home calls ncPushIfChanged() when it is back in front. When either database changed since the last look,
// it runs the Nextcloud app in the background (launch code ncPushCmd): the app writes only the changed,
// new and deleted records to /PALM/Nextcloud/out and drops a "push" request, which ncsync.sh sends
// without downloading anything. Nothing happens when Nextcloud isn't set up. Cost when nothing changed:
// two database lookups.
#ifndef NCPUSH_H
#define NCPUSH_H
#define ncPushCmd (sysAppLaunchCmdCustomBase + 1)

static UInt32 ncModNum(const char *name) {
  LocalID id = DmFindDatabase(0, name);
  UInt32 mod = 0;
  if (id) DmDatabaseInfo(0, id, NULL, NULL, NULL, NULL, NULL, NULL, &mod, NULL, NULL, NULL, NULL);
  return mod;
}

static void ncPushIfChanged(void) {
  static UInt32 lastAppt = 0xffffffff, lastAddr = 0xffffffff;   // first call after start: always look
  UInt32 appt = ncModNum("DatebookDB"), addr = ncModNum("AddressDB"), result;
  LocalID app;
  if (appt == lastAppt && addr == lastAddr) return;
  if ((app = DmFindDatabase(0, "Nextcloud")) != 0)
    SysAppLaunch(0, app, sysAppLaunchFlagNewGlobals, ncPushCmd, NULL, &result);
  lastAppt = ncModNum("DatebookDB");   // the push itself clears the dirty flags
  lastAddr = ncModNum("AddressDB");
}
#endif

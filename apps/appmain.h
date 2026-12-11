// Shared event loop / PilotMain. Needs MainHandler, loadPrefs, CREATOR, state 's'.
static Boolean AppHandleEvent(EventType *e) {
  if (e->eType == frmLoadEvent) {
    FormType *frm = FrmInitForm(e->data.frmLoad.formID);
    FrmSetActiveForm(frm);
    FrmSetEventHandler(frm, MainHandler);
    return true;
  }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  Err err;
  if (cmd == sysAppLaunchCmdNormalLaunch) {
    loadPrefs();
    FrmGotoForm(MainForm);
    do {
      EvtGetEvent(&e, evtWaitForever);
      if (SysHandleEvent(&e)) continue;
      if (MenuHandleEvent(NULL, &e, &err)) continue;
      if (AppHandleEvent(&e)) continue;
      FrmDispatchEvent(&e);
    } while (e.eType != appStopEvent);
    PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(s), true);
    FrmCloseAllForms();
  }
  return 0;
}

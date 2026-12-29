/*
	OSGLUKND.c: Mini vMac on a pipe, for e-ink viewers.

	Modelled on OSGLUNDS.c of Mini vMac, Copyright (C) 2012 Paul C. Pratt, Lazyone, Michael Hanni.
	You can redistribute it and/or modify it under the terms of version 2 of the GNU General Public
	License as published by the Free Software Foundation. It is distributed in the hope that it will
	be useful, but WITHOUT ANY WARRANTY; see the license for more details (COPYING.txt).

	No window, no sound. Changed rows go to stdout; the mouse and the keys come in on stdin ("k CODE 1|0": a Mac key code
	down or up):
	  out: 'F', top, bottom (16 bit, big endian), then (bottom - top) * 64 bytes, 1 = black
	  in:  "m x y\n" move, "d\n" button down, "u\n" button up, "q\n" or end of file: stop
	vMac.ROM and disk1.dsk ... disk9.dsk are read from the working directory.
*/
#include "CNFGRAPI.h"
#include "SYSDEPNS.h"
#include "ENDIANAC.h"
#include "MYOSGLUE.h"
#include "STRCONST.h"

GLOBALOSGLUPROC MyMoveBytes(anyp srcPtr, anyp destPtr, si5b byteCount)
{
	(void) memcpy((char *)destPtr, (char *)srcPtr, byteCount);
}

#define NeedCell2PlainAsciiMap 1
#include "INTLCHAR.h"
#define WantColorTransValid 0
#include "COMOSGLU.h"
#include "CONTROLM.h"
#include "PBUFSTDC.h"

/* no clipboard to share with the Kindle */
GLOBALOSGLUFUNC tMacErr HTCEexport(tPbuf i)
{
	PbufDispose(i);
	return mnvm_miscErr;
}

GLOBALOSGLUFUNC tMacErr HTCEimport(tPbuf *r)
{
	UnusedParam(r);
	return mnvm_miscErr;
}

/* --- drives --- */

static FILE *Drives[NumDrives];

GLOBALOSGLUFUNC tMacErr vSonyTransfer(blnr IsWrite, ui3p Buffer,
	tDrive Drive_No, ui5r Sony_Start, ui5r Sony_Count,
	ui5r *Sony_ActCount)
{
	tMacErr err = mnvm_miscErr;
	ui5r n = 0;

	if (0 == fseek(Drives[Drive_No], Sony_Start, SEEK_SET)) {
		n = IsWrite ? fwrite(Buffer, 1, Sony_Count, Drives[Drive_No])
			: fread(Buffer, 1, Sony_Count, Drives[Drive_No]);
		if (IsWrite) {
			fflush(Drives[Drive_No]);
		}
		if (n == Sony_Count) {
			err = mnvm_noErr;
		}
	}
	if (nullpr != Sony_ActCount) {
		*Sony_ActCount = n;
	}
	return err;
}

GLOBALOSGLUFUNC tMacErr vSonyGetSize(tDrive Drive_No, ui5r *Sony_Count)
{
	long v;

	if (0 == fseek(Drives[Drive_No], 0, SEEK_END)
		&& (v = ftell(Drives[Drive_No])) >= 0)
	{
		*Sony_Count = v;
		return mnvm_noErr;
	}
	return mnvm_miscErr;
}

GLOBALOSGLUFUNC tMacErr vSonyEject(tDrive Drive_No)
{
	DiskEjectedNotify(Drive_No);
	fclose(Drives[Drive_No]);
	Drives[Drive_No] = NULL;
	return mnvm_noErr;
}

static void InsertDisks(void)
{
	char name[] = "disk1.dsk";
	tDrive d;
	int i;

	for (i = 1; i <= 9; ++i) {
		blnr locked = falseblnr;
		FILE *f;

		name[4] = '0' + i;
		if (NULL == (f = fopen(name, "rb+"))) {
			locked = trueblnr;
			f = fopen(name, "rb");
		}
		if (NULL == f || ! FirstFreeDisk(&d)) {
			break;
		}
		Drives[d] = f;
		DiskInsertNotify(d, locked);
	}
}

static void EjectAll(void)
{
	tDrive i;

	for (i = 0; i < NumDrives; ++i) {
		if (vSonyIsInserted(i)) {
			(void) vSonyEject(i);
		}
	}
}

/* --- ROM --- */

static blnr LoadMacRom(void)
{
	FILE *f = fopen(RomFileName, "rb");

	if (NULL != f) {
		if (kROM_Size != fread(ROM, 1, kROM_Size, f)) {
			MacMsgOverride(kStrShortROMTitle, kStrShortROMMessage);
		} else {
			(void) ROM_IsValid();
		}
		fclose(f);
	}
	return trueblnr;
}

/* --- video out --- */

LOCALPROC HaveChangedScreenBuff(ui4r top, ui4r bottom)
{
	ui3b head[5];

	head[0] = 'F';
	head[1] = top >> 8;
	head[2] = top & 0xff;
	head[3] = bottom >> 8;
	head[4] = bottom & 0xff;
	if (fwrite(head, 1, 5, stdout) != 5
		|| fwrite(GetCurDrawBuff() + (uimr)top * (vMacScreenWidth / 8),
			vMacScreenWidth / 8, bottom - top, stdout)
			!= (size_t)(bottom - top)
		|| fflush(stdout) != 0)
	{
		ForceMacOff = trueblnr; /* the viewer is gone */
	}
}

LOCALPROC MyDrawChangesAndClear(void)
{
	if (ScreenChangedBottom > ScreenChangedTop) {
		HaveChangedScreenBuff(ScreenChangedTop, ScreenChangedBottom);
		ScreenClearChanges();
	}
}

GLOBALOSGLUPROC DoneWithDrawingForTick(void)
{
	MyDrawChangesAndClear();
}

/* --- input --- */

static void ReadInput(void)
{
	static char line[64];
	static int n = 0;
	char c;
	ssize_t got;

	while ((got = read(0, &c, 1)) == 1) {
		if (c != '\n') {
			if (n < (int)sizeof(line) - 1) {
				line[n++] = c;
			}
			continue;
		}
		line[n] = 0;
		n = 0;
		if (line[0] == 'm') {
			int x, y;

			if (sscanf(line + 1, "%d %d", &x, &y) == 2) {
				MyMousePositionSet(x < 0 ? 0 : x >= vMacScreenWidth ? vMacScreenWidth - 1 : x,
					y < 0 ? 0 : y >= vMacScreenHeight ? vMacScreenHeight - 1 : y);
			}
		} else if (line[0] == 'k') {
			int key, down;

			if (sscanf(line + 1, "%d %d", &key, &down) == 2 && key >= 0 && key < 128) {
				Keyboard_UpdateKeyMap2((ui3r)key, down != 0);
			}
		} else if (line[0] == 'd' || line[0] == 'u') {
			MyMouseButtonSet(line[0] == 'd');
		} else if (line[0] == 'q') {
			ForceMacOff = trueblnr;
		}
	}
	if (got == 0) {
		ForceMacOff = trueblnr;
	}
}

/* --- time --- */

#include "DATE2SEC.h"

#define MyInvTimeStep 16626 /* microseconds per Mac tick, 60.147 Hz */

static long long NextTickAt;
LOCALVAR ui5b TrueEmulatedTime = 0;
static ui5b TimeDelta;
static ui5b NewMacDateInSeconds;

static long long NowUs(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long long)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}

static void UpdateTrueEmulatedTime(void)
{
	long long now = NowUs();

	NewMacDateInSeconds = (ui5b)(now / 1000000) + TimeDelta;
	if (now - NextTickAt > 4 * MyInvTimeStep) {
		/* interrupted: forget what was missed */
		++TrueEmulatedTime;
		NextTickAt = now + MyInvTimeStep;
	}
	while (now >= NextTickAt) {
		++TrueEmulatedTime;
		NextTickAt += MyInvTimeStep;
	}
}

static blnr InitLocationDat(void)
{
	time_t t = time(NULL);
	struct tm *s = localtime(&t);

	TimeDelta = Date2MacSeconds(s->tm_sec, s->tm_min, s->tm_hour,
		s->tm_mday, 1 + s->tm_mon, 1900 + s->tm_year)
		- (ui5b)(NowUs() / 1000000);
	NextTickAt = NowUs();
	UpdateTrueEmulatedTime();
	CurMacDateInSeconds = NewMacDateInSeconds;
	return trueblnr;
}

/* --- main program flow --- */

LOCALPROC CheckForSavedTasks(void)
{
	static blnr stopped = trueblnr;

	if (MyEvtQNeedRecover) {
		MyEvtQNeedRecover = falseblnr;
		MyEvtQTryRecoverFromFull();
	}
	if (RequestMacOff) {
		RequestMacOff = falseblnr;
		ForceMacOff = trueblnr;
	}
	if (ForceMacOff) {
		return;
	}
	if (stopped != SpeedStopped) {
		stopped = SpeedStopped;
		NextTickAt = NowUs();
	}
	if ((nullpr != SavedBriefMsg) & ! MacMsgDisplayed) {
		MacMsgDisplayOn();
	}
	if (NeedWholeScreenDraw) {
		NeedWholeScreenDraw = falseblnr;
		ScreenChangedAll();
	}
}

GLOBALOSGLUFUNC blnr ExtraTimeNotOver(void)
{
	UpdateTrueEmulatedTime();
	return TrueEmulatedTime == OnTrueTime;
}

GLOBALOSGLUPROC WaitForNextTick(void)
{
	for (;;) {
		ReadInput();
		CheckForSavedTasks();
		if (ForceMacOff) {
			return;
		}
		if (SpeedStopped) {
			MyDrawChangesAndClear();
			usleep(20000);
			continue;
		}
		if (! ExtraTimeNotOver()) {
			break;
		}
		usleep(2000);
	}
	CurMacDateInSeconds = NewMacDateInSeconds;
	OnTrueTime = TrueEmulatedTime;
}

#include "PROGMAIN.h"

LOCALPROC ReserveAllocAll(void)
{
	ReserveAllocOneBlock(&ROM, kROM_Size, 5, falseblnr);
	ReserveAllocOneBlock(&screencomparebuff, vMacScreenNumBytes, 5, trueblnr);
#if UseControlKeys
	ReserveAllocOneBlock(&CntrlDisplayBuff, vMacScreenNumBytes, 5, falseblnr);
#endif
	EmulationReserveAlloc();
}

static blnr AllocMyMemory(void)
{
	uimr n;

	ReserveAllocOffset = 0;
	ReserveAllocBigBlock = nullpr;
	ReserveAllocAll();
	n = ReserveAllocOffset;
	ReserveAllocBigBlock = (ui3p)calloc(1, n);
	if (NULL == ReserveAllocBigBlock) {
		return falseblnr;
	}
	ReserveAllocOffset = 0;
	ReserveAllocAll();
	return n == ReserveAllocOffset;
}

int main(void)
{
	signal(SIGPIPE, SIG_IGN);
	fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK);
	if (AllocMyMemory() && LoadMacRom()) {
		InsertDisks();
		InitLocationDat();
		if (WaitForRom()) {
			ProgramMain();
		}
	}
	EjectAll();
	return 0;
}

PROGRAM=Offgrid
SOURCE=offgrid.c
RCP=resource.rcp
APPNAME=Offgrid
APPID=Kogr

include ../common.mak
include ../commonp.mak
include ../app.mak

# map.h is included by offgrid.c, ../map.h (shared with Mesh) by map.h: a change there rebuilds it
offgrid.o: map.h track.h library.h ../map.h ../kui.h ../tz.h

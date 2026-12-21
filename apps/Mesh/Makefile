PROGRAM=Mesh
SOURCE=mesh.c
RCP=resource.rcp
APPNAME=Mesh
APPID=Kmsh

include ../common.mak
include ../commonp.mak
include ../app.mak

# ../map.h (the offline map, shared with Offgrid) is included by mesh.c: a change there rebuilds it
mesh.o: ../map.h ../kui.h ../tz.h

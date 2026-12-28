P=${LIBSMB2_SOURCE:-"$HOME/Antigravity/MyLoveSwitch/outputs/brerun-1.2-series/research-kanso/switch2-gamevault/console/vendor/libsmb2"}
if [ "$1" = host ];then
 smb=build/tools/host-smb
 if ! test -f "$smb/lib/libsmb2.a";then
 cmake -S "$P" -B "$smb" -DENABLE_EXAMPLES=OFF -DENABLE_LIBKRB5=OFF -DENABLE_GSSAPI=OFF -DBUILD_SHARED_LIBS=OFF -DCMAKE_POLICY_VERSION_MINIMUM=3.5
 cmake --build "$smb" -j6 --target smb2
 fi
else
 smb=build/tools/smb
 test -f "$smb/lib/libsmb2.a" || bash tools/smb.sh
fi
netlibs=(-I"$P/include" "$smb/lib/libsmb2.a" -lcurl -lexpat)

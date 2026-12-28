format=$(python3 -c 'import json,pathlib;print(pathlib.Path(json.load(open("local-links.json"))["baseline-verified.nro"]).parent/"base/sources/native-cheese/source/basic-launcher/nro-format.c")')
if [ "$1" = "host" ];then
 cc=(gcc -fsanitize=address,undefined -g)
else
 cc=(aarch64-none-elf-gcc -D__SWITCH__ -D__SWITCH2__ -isystem "$DEVKITPRO/libounce/include" -mcpu=cortex-a78c+crypto -mtp=soft -fPIE -ffunction-sections -fdata-sections -O2)
fi
"${cc[@]}" -c "$format" -o "$d/nro.o"
"${cc[@]}" -c tools/catalog.c -o "$d/catalog.o"

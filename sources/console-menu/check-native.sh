#!/bin/sh
set -eu
cd "$(dirname "$0")"
mkdir -p build
dir=$(mktemp -d)
trap 'python3 -c "import shutil,sys;shutil.rmtree(sys.argv[1])" "$dir"' EXIT
for test in menu-route menu-return menu-view library-preference;do
 extra=''
 if [ "$test" = menu-view ]; then extra=dualboot/kit/src/menu-view.c; fi
 cc -std=gnu11 -Wall -Wextra -Werror -fsanitize=address,undefined -O1 "dualboot/kit/tests/$test.c" $extra -lm -o "$dir/$test"
 (cd "$dir" && "./$test" .)
done
magick "$dir/menu-7.ppm" build/startup.png
magick "$dir/menu-8.ppm" build/startup-iz2s.png
magick "$dir/menu-9.ppm" build/startup-kaihen.png

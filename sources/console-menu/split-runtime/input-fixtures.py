"""Build isolated guest fixtures that sample the virtual pad less frequently than the launcher."""
from pathlib import Path
import argparse
import shutil

cli = argparse.ArgumentParser(description=__doc__)
cli.add_argument("root", type=Path, help="ns1-native workspace")
cli.add_argument("src", type=Path, help="console-menu/native-build")
cli.add_argument("dest", type=Path, help="new test directory outside native-build")
cli.add_argument("--slow-right", action="store_true",
                 help="Run one pane at a slow cadence and inject taps just after its uploads")
opts = cli.parse_args()
root, src, dest = opts.root.resolve(), opts.src.resolve(), opts.dest.resolve()
if dest.is_relative_to(src):
    cli.error("the new directory must be outside native-build")
dest.mkdir()

def replace(text, target, changed):
    if text.count(target) != 1:
        raise ValueError("Unexpected fixture source revision")
    return text.replace(target, changed)


s=(root/'tests/split-vi2.c').read_text()
s=replace(s,'    for(int j=0;j<90;j++){','''    PadState test_pad;
    padConfigureInput(1,HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&test_pad);
    unsigned received=0, unexpected=0, releases=0;
    const u64 target_button=SIDE==1 ? HidNpadButton_X : HidNpadButton_A;
    for(int j=0;j<90;j++){
        if ((j%2)==0) {
            padUpdate(&test_pad);
            u64 down=padGetButtonsDown(&test_pad);
            if(down & target_button) ++received;
            if(padGetButtonsUp(&test_pad)&target_button) ++releases;
            if(down & ~target_button) ++unexpected;
        }''')
s=replace(s,'    const char* done=SIDE', '''    char summary[100];
    int length=snprintf(summary,sizeof summary,"Controller pane=%d taps=%u releases=%u other=%u",
                      SIDE,received,releases,unexpected);
    svcOutputDebugString(summary,length);
    const char* done=SIDE''')
if opts.slow_right:
    s=replace(s,'if ((j%2)==0)', 'if (SIDE==2 || (j%2)==0)')
    s=replace(s,'for(int j=0;j<90;j++){','for(int j=0;j<135;j++){')
    s=replace(s,'svcSleepThread(50000000);',
              'svcSleepThread(SIDE==2 && j<9 ? 400000000 : 50000000);')
(dest/'taps.c').write_text(s)
for part in ('native','status'):
 shutil.copytree(src/part,dest/part)
p=dest/'status/tests/split-launcher.c'
s=replace(p.read_text(),'    test.current_buttons = test.input[test.input_count++];','''    if (test.observe_pair && test.paired_at && !test.touch_input &&
        test.app_frames_received[0]>=3 && test.app_frames_received[1]>=3) {
        static bool scheduled;
        if (!scheduled) {
            scheduled=true;
            unsigned base=test.input_count;
            assert(base+220<TEST_FRAMES);
            for(unsigned i=0;i<3;++i) {
                unsigned start=base+2+i*32;
                test.input[start]=test.input[start+1]=1;
                test.input[start+112]=test.input[start+113]=4;
            }
            test.input[base+96]=3u<<10;
            test.input[base+98]=4;
            test.input[base+100]=2;
            fprintf(stderr,"controller test start %u\\n",base);
        }
    }
    test.current_buttons = test.input[test.input_count++];''')
if opts.slow_right:
    # Three right-pane taps. The other pane continues presenting normally.
    # Wait for the third release before changing focus via the overlay.
    begin=s.index('        static bool scheduled;')
    end=s.index('    }\n    test.current_buttons =', begin)
    s=s[:begin]+'''        static unsigned next_frame=3;
        if (test.app_frames_received[1]>=next_frame && next_frame<=9) {
            unsigned base=test.input_count;
            assert(base+100<TEST_FRAMES);
            if (next_frame==3)
                fprintf(stderr,"controller test start %u\\n",base);
            if (next_frame<9) {
                test.input[base+2]=test.input[base+3]=1;
            } else {
                test.input[base]=3u<<10;
                test.input[base+2]=4;
                test.input[base+4]=2;
                for(unsigned i=0;i<3;++i) {
                    unsigned start=base+16+i*32;
                    test.input[start]=test.input[start+1]=4;
                }
            }
            next_frame+=2;
        }
''' + s[end:]
p.write_text(s)

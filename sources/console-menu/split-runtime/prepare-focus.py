"""Prepare a private Cheese / OunceShell host test with the launcher startup policy."""
import argparse
from pathlib import Path
import shutil

cli = argparse.ArgumentParser(description=__doc__)
cli.add_argument("src", type=Path, help="console-menu/native-build")
cli.add_argument("dest", type=Path, help="new test directory outside native-build")
opts = cli.parse_args()
src, d = opts.src.resolve(), opts.dest.resolve()
if d.is_relative_to(src) or d.exists():
    cli.error("use a fresh path outside native-build")
for name in ("native", "status"):
    shutil.copytree(src / name, d / name)


def replace(s, a, b):
    if s.count(a) != 1:
        raise ValueError("Launcher test code changed, expected one " + repr(a))
    return s.replace(a, b)


# Inject input after both real guests have drawn. Record the source frames
# before and after the taps. Only the temporary test copy is changed.
p=d/"native/split-mode.h"
p.write_text(replace(p.read_text(),'                ns1_input_publish(&guest->input, WG(app_controls[slot], 8), axes,',r'''                if(test.a_sent && test.input_count==test.a_sent+1) {
                    fprintf(stderr,"routed pane=%u focus=%u input=%u buttons=%llu\n",slot,windows.focus,input_mask,(unsigned long long)WG(app_controls[slot],8));
                    assert(windows.focus==SPLIT_RIGHT && input_mask==SPLIT_RIGHT && WG(app_controls[slot],8)==(slot?SPLIT_PAD_A:0));
                }
                if (test.sent_at && test.input_count==test.sent_at+1) {
                    fprintf(stderr,"routed pane=%u focus=%u input=%u buttons=%llu\n",slot,windows.focus,input_mask,(unsigned long long)WG(app_controls[slot],8));
                    assert(windows.focus==SPLIT_LEFT && input_mask==SPLIT_LEFT && WG(app_controls[slot],8)==(slot?0:SPLIT_PAD_X));
                }
                ns1_input_publish(&guest->input, WG(app_controls[slot], 8), axes,'''))
p=d/"status/tests/split-launcher.c"
s=p.read_text()
s=replace(s,'    if (test.observe_pair && test.refreshed_mask==SPLIT_BOTH && test.input_count>=32*60) return true;', '')
s=replace(s,'    unsigned app_frames_received[2];','    unsigned app_frames_received[2], sent_at, response_at, a_sent, a_seen; unsigned char prior_right[320*180*4];')

s=replace(s,'    test.current_buttons = test.input[test.input_count++];',r'''    if(test.observe_pair && test.paired_at && test.app_frames_received[0]>=3 &&
       test.app_frames_received[1]>=2 && !test.a_sent) {
        test.a_sent=test.input_count;
        assert(test.a_sent+120<TEST_FRAMES);
        memcpy(test.prior_right,test.staging[1],sizeof test.prior_right);
        for(unsigned j=test.a_sent;j<test.a_sent+2;++j)test.input[j]=1u;
        fprintf(stderr,"probe-right-A at %u\n",test.a_sent);
    }
    if(test.a_sent && test.input_count > test.a_sent+220 && (test.a_seen || test.input_count > test.a_sent+1800) && !test.sent_at) {
        unsigned t=test.input_count;
        assert(t+134 < TEST_FRAMES);
        test.input[t]=3u<<10; /* + and - */
        test.input[t+2]=1u<<2; /* focus */
        test.input[t+4]=1u<<1; /* close overlay */
        test.sent_at=t+10;
        for(unsigned j=test.sent_at;j<test.sent_at+2;++j)test.input[j]=1u<<2;
        fprintf(stderr,"probe-left-X at %u\n",test.sent_at);
    }
    test.current_buttons = test.input[test.input_count++];''')
s=replace(s,'            ++test.app_frames_received[slot];',r'''        {
            ++test.app_frames_received[slot];
            if(mask==3){
                if(!slot && test.sent_at && test.input_count>test.sent_at && !test.response_at)
                    test.response_at=test.input_count;
                if(slot && test.a_sent && !test.a_seen){
                    unsigned changes=0;
                    for(unsigned pos=22*320*4;pos<166*320*4;pos++)
                        changes+=test.staging[1][pos]!=test.prior_right[pos];
                    if(changes>180) {
                        test.a_seen=test.input_count;
                        fprintf(stderr,"probe-right-changed at %u bytes=%u\n",test.a_seen,changes);
                    }
                }
                char name[80];
                snprintf(name,sizeof name,"%s-%s.bgra",slot?"right":"left",(slot?test.a_sent:test.sent_at)?"after":"before");
                FILE* capture=fopen(name,"wb");
                assert(capture && fwrite(test.staging[slot],1,320*180*4,capture)==320*180*4);
                fclose(capture);
            }
        }''')
s=replace(s,'    if (c->stop) return true;', '''    if (test.frame_timeout || test.prepare_timeout || test.traced_closed) return true;
    if(test.observe_pair && test.refreshed_mask==3 && test.response_at &&
       test.input_count>test.response_at+120 && test.input_count>test.sent_at+120)return true;
    if(test.sent_at && test.input_count>test.sent_at+7800)return true;
    if (c->stop) return true;''')
s=replace(s,'    out[6] = test.input_count;', '''    out[6] = test.input_count;
    fprintf(stderr,"long host probe pair=%llu refresh=%u sent=%u response=%u polls=%u\\\\n",
            (unsigned long long)test.paired_at,test.refreshed_mask,test.sent_at,test.response_at,test.input_count);
    FILE* report=fopen("long-session.json","w");
    assert(report);
    fprintf(report,"[%llu,%u,%u,%u,%u]",(unsigned long long)test.paired_at,
            test.refreshed_mask,test.sent_at,test.response_at,test.input_count);
    fclose(report);''')
p.write_text(s)

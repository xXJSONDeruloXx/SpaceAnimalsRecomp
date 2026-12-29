"""Exercise the exact Relay input edge and preference code without a physical pad."""
from pathlib import Path
import subprocess,tempfile,os
here=Path(__file__).resolve().parent
src=(here.parent/'runtime/os/input.cpp').read_text(encoding='utf8')
edge=src.split('static bool armed = false;',1)[1].split('#endif',1)[0]
settings=(here/'bridge.cpp').read_text().split('namespace hos {',1)[1].split('void relay_package',1)[0]
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    cpp=d/'test.cpp'
    cpp.write_text('''
#include <windows.h>
#include <atomic>
#include <cassert>
#include <string>
bool ready=true,playing=false,focused=true;
namespace menu { void avis(const char*,int){assert(false);} }
namespace Settings { enum { P_STICK_G=5 }; }
struct {bool xinput=true;} p;
int count=0;
void relay_toggle(){++count;}
bool gfx_window_focused(){return focused;}
'''+settings+'''
void sample(unsigned brut,bool hidden=false){
    bool reserve=relay_l3_enabled()&&relay_available()&&focused;
    static bool armed=false;
'''+edge+'''
}
int main(int argc,char**){
    if(argc>1){assert(!relay_l3_enabled());return 0;}
    assert(relay_l3_enabled());
    sample(0);sample(32);sample(32);sample(32);assert(count==1);
    sample(0);sample(32);assert(count==2);
    sample(0);sample(32,true);sample(32);assert(count==2);
    sample(0);ready=false;sample(32);ready=true;sample(32);assert(count==2);
    focused=false;sample(0);focused=true;sample(32);assert(count==2);
    relay_set_l3(0);sample(0);sample(32);assert(count==2);
    relay_set_l3(1);sample(32);sample(0);sample(32);assert(count==3);
    relay_set_l3(0);
}
''')
    gcc='g++'
    exe=d/'pad.exe'
    env=dict(os.environ,FLIGHT_DIR=tmp)
    env.pop('FLIGHT_TEST',None)
    subprocess.run([gcc,'-static',cpp,'-o',exe],check=True)
    subprocess.run([exe],env=env,check=True)
    subprocess.run([exe,'reload'],env=env,check=True)
    print('PASS press, hold, release, menu, availability, focus, disable, re-enable, process restart')

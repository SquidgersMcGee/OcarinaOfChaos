"""Execute the actual prepare-only completion branch with game-free call stubs."""
import argparse, subprocess, tempfile
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--source',type=Path,default=Path(__file__).resolve().parents[1]);p.add_argument('--cxx',default='clang++');a=p.parse_args()
s=(a.source/'gpu/vk/vk_main.cpp').read_text(encoding='utf-8');start=s.index('if (prepare_only()) {');at=s.index('{',start)+1;end=at;depth=1
while depth:
    depth+=(s[end]=='{')-(s[end]=='}');end+=1
body=s[at:end-1]
cpp=r"""
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
using std::size_t;
std::vector<int> calls;
bool rebuild=false,now=true,watched=false,supervised=false;
int stop_after=0;
struct {struct {unsigned vendorID=0x10de;} props;} dev;
struct PrepareStopWatch{PrepareStopWatch(){watched=true;}~PrepareStopWatch(){watched=false;}};
void prepare_supervised(){if(!calls.empty())std::exit(4);supervised=true;}
bool prepare_stopped(){for(int c:calls)if(c==stop_after)return true;return false;}
bool prepare_run(void(*)(size_t,size_t),bool background){if(background||!watched||!supervised)std::exit(3);calls.push_back(1);return true;}
bool pcache_carry_rebuild(){return rebuild;}
bool predict_before_title(bool prepared){if(!prepared)std::exit(5);return now;}
void predict_plan_ensure(){calls.push_back(6);}
void predict_background(){calls.push_back(7);}
void pcache_carry_done(){calls.push_back(8);}
void predict_run(void(*)(size_t,size_t)){calls.push_back(5);}
void precompile_run(void(*)(size_t,size_t)){calls.push_back(2);}
void pipeline_cache_save(bool force){if(!force||watched)std::exit(2);calls.push_back(3);}
std::string skipped_path(){return "sentinel";}
void fsr4_prepare_shaders(){}
int fake_remove(const char*){calls.push_back(4);return 0;}
#define remove fake_remove
bool run(){
"""+body+r"""
}
bool ran(std::vector<int> want){calls.clear();supervised=false;return run()&&calls==want;}
int main(){
bool ok=ran({1,5,6,2,7,3,8,4});
rebuild=true;ok=ran({1,1,5,6,2,7,3,8,4})&&ok;rebuild=false;
now=false;ok=ran({1,6,2,7,3,8,4})&&ok;now=true;
stop_after=1;ok=ran({1,3})&&ok;
stop_after=5;ok=ran({1,5,3})&&ok;
stop_after=2;ok=ran({1,5,6,2,7,3})&&ok;
if(!ok){std::fputs("FAIL: preparation must synchronously force cache save before clearing skipped marker\n",stderr);return 1;}std::puts("PASS: actual preparation branch forces save after precompile before marker cleanup");}
"""
with tempfile.TemporaryDirectory(prefix='prepare-cache-') as tmp:
    src=Path(tmp)/'fixture.cpp';exe=Path(tmp)/'fixture.exe';src.write_text(cpp)
    subprocess.run([a.cxx,'-std=c++20',str(src),'-o',str(exe)],check=True);subprocess.run([str(exe)],check=True)

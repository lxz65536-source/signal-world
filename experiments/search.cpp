// Exploratory fast solver. Only the observer below compares shapes.
// Compile with C++17 and -Icore. The full World replay is authoritative.
#include "engine.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <sstream>
#include <tuple>
using namespace std;

namespace {
constexpr int T = 40, W = 2*T + 16, CAP = 144;
struct Rule { int diag, self, low, high, hold; };
struct Cell { int i, s; };
using Shape = vector<Cell>;
using History = array<Shape,T+1>;
struct Scratch {
    int field[W*W]{}, site[W*W]{}, owner[W*W]{}, touched[W*W];
    History frame;
    void step(const Shape& now, Shape& next, const Rule& r) {
        int n=0;
        auto add = [&](int i,int v) {
            if (!site[i]) { touched[n++]=i; site[i]=2; }
            field[i]+=v;
        };
        for(auto p:now) {
            int i=p.i,v=p.s;
            add(i,r.self*v); site[i]=v;
            add(i-1,2*v); add(i+1,2*v); add(i-W,2*v); add(i+W,2*v);
            if(r.diag) for(int j:{i-W-1,i-W+1,i+W-1,i+W+1}) add(j,r.diag*v);
        }
        next.clear();
        for(int k=0;k<n;++k) {
            int i=touched[k],v=field[i],a=abs(v);
            if(a>=max(1,r.low-(site[i]!=2?r.hold:0)) && a<=r.high)
                next.push_back({i,v>0?1:-1});
            site[i]=field[i]=0;
        }
        if(int(next.size())<=CAP) sort(next.begin(),next.end(),[](Cell a,Cell b){return a.i<b.i;});
    }
    // Exact, full-field tiling by translates. Greedily remove in row-major
    // order, which is the order of the copies' first cells. No subwindows.
    bool tiles(const Shape& p,const Shape& q,vector<int>& shifts) {
        shifts.clear();
        for(auto a:q) owner[a.i]=a.s;
        bool ok=true;
        for(auto a:q) {
            if(abs(owner[a.i])!=1) continue;
            int shift=a.i-p[0].i;
            shifts.push_back(shift);
            for(auto b:p) {
                int u=b.i+shift;
                if(u>=W*W || owner[u]!=b.s) { ok=false; break; }
                for(int j:{u-W-1,u-W,u-W+1,u-1,u+1,u+W-1,u+W,u+W+1})
                    if(owner[j] > 1 && owner[j] != 1+int(shifts.size())) { ok=false; break; }
                if(!ok) break;
                owner[u]=1+int(shifts.size());
            }
            if(!ok) break;
        }
        for(auto a:q) owner[a.i]=0;
        return ok;
    }
};
bool connected(const Shape& p) {
    vector<int> open{0}; vector<bool> seen(p.size()); seen[0]=true;
    for(size_t i=0;i<open.size();++i) {
        int u=p[open[i]].i;
        for(size_t k=1;k<p.size();++k) if(!seen[k]) {
            int v=p[k].i;
            if(abs(u%W-v%W)<=1 && abs(u/W-v/W)<=1) {seen[k]=true;open.push_back(int(k));}
        }
    }
    return open.size()==p.size();
}
string encode(const Shape& p) {
    ostringstream out;
    for(auto a:p) out<<a.i%W-p[0].i%W<<':'<<a.i/W-p[0].i/W<<':'<<a.s<<' ';
    return out.str();
}

// Post-discovery screen for a nonuniform two-row band. This checks the
// entire state and is used only as an observer, after a completed update.
string band(const Shape& p, bool rotate) {
    if (p.size()<12 || p.size()%2) return {};
    int xmin=W,xmax=-1,ymin=W,ymax=-1;
    for (auto c:p) {
        int x=rotate?c.i/W:c.i%W, y=rotate?c.i%W:c.i/W;
        xmin=min(xmin,x); xmax=max(xmax,x); ymin=min(ymin,y); ymax=max(ymax,y);
        if (ymax-ymin>2) return {};
    }
    if (ymax-ymin!=2 || int(p.size())!=2*(xmax-xmin+1)) return {};
    int val[W][3]={};
    for (auto c:p) {
        int x=rotate?c.i/W:c.i%W, y=rotate?c.i%W:c.i/W;
        val[x-xmin][y-ymin]=c.s;
    }
    string bits;
    int axis=0;
    for (int x=0;x<=xmax-xmin;++x) {
        int b=val[x][0]?0:1;
        int s=val[x][1];
        if (!s || val[x][2*b]!=s || val[x][2-2*b]) return {};
        int sign=(x+b)%2?-s:s;
        if (axis && axis!=sign) return {};
        axis=sign;
        bits+=char('0'+b);
    }
    return bits;
}

string scanBands(int firstSeed,int n,bool rectangle) {
    const Rule r{-1,4,3,4,1};
    Scratch sim;
    ostringstream result;
    int large=0;
    for (int seed=firstSeed;seed<firstSeed+n;++seed) {
        sw::Mulberry32 rng(seed);
        int width=rectangle?6+int(6*rng.next()):3+int(4*rng.next());
        int height=rectangle?2+int(4*rng.next()):width;
        double density=.2+.6*rng.next();
        auto& frames=sim.frame;
        auto& start=frames[0];start.clear();
        for (int y=0;y<height;++y) for (int x=0;x<width;++x)
            if (rng.next()<density) start.push_back({(T+4+y)*W+T+4+x,rng.next()<.5?1:-1});
        for (int t=1;t<=12;++t) {
            auto& current=frames[t];
            sim.step(frames[t-1],current,r);
            if (current.empty()) break;
            // Unlike the broad parameter screen, finish even large worlds.
            if (t==12 && int(current.size())>CAP) ++large;
            string word=band(current,false);
            if (word.empty()) word=band(current,true);
            if (word.empty()) continue;
            result<<"candidate,"<<int(rectangle)<<','<<seed<<','<<t<<','<<word<<','<<encode(start)<<'\n';
            break;
        }
    }
    result<<"batch,"<<int(rectangle)<<','<<firstSeed<<','<<n<<','<<large<<",\n";
    return result.str();
}
string sweep(const Rule r, int start, int count, bool returns, bool full) {
    Scratch sim;
    vector<int> shifts;
    ostringstream hits;
    int total=0, extinct=0, overflow=0, steady=0, mixed=0, single=0;
    int shown[2]{};
    for(int seed=start;seed<start+count;++seed) {
        sw::Mulberry32 rng(seed);
        History& frames=sim.frame;
        Shape& first=frames[0]; first.clear();
        int side=3+int(rng.next()*4);
        double density=.2+.6*rng.next();
        for(int y=0;y<side;++y) for(int x=0;x<side;++x) if(rng.next()<density)
            first.push_back({(T+4+y)*W+T+4+x,rng.next()<.5?1:-1});
        ++total;
        bool observed=false;
        for(int t=1;t<=T;++t) {
            Shape& now=frames[t];
            sim.step(frames[t-1],now,r);
            if(now.empty()) { if (!observed) ++extinct; break; }
            if (observed) continue;
            if(int(now.size())>CAP) {
                if (!full) { ++overflow; break; }
                sort(now.begin(),now.end(),[](Cell x,Cell y){return x.i<y.i;});
            }
            bool done=false;
            for(int s=t-1;s>=0;--s) {
                const Shape& old=frames[s];
                if(old.size()>now.size() || old.empty() || now.size()%old.size() || old[0].s!=now[0].s) continue;
                if(old.size()==now.size()) {
                    if (returns && old.size()>=3 && sim.tiles(old,now,shifts)) {
                        int dx=now.front().i%W-old.front().i%W, dy=now.front().i/W-old.front().i/W;
                        if ((dx || dy || t-s>2) && shown[int(dx!=0 || dy!=0)]++<12) {
                            hits<<"return,"<<r.diag<<','<<r.self<<','<<r.low<<','<<r.high<<','<<r.hold<<','
                                <<seed<<','<<s<<','<<t<<','<<old.size()<<','<<dx<<','<<dy<<','<<encode(old)<<'\n';
                        }
                        ++steady;done=true;break;
                    }
                    if(equal(now.begin(),now.end(),old.begin(),[](Cell a,Cell b){return a.i==b.i && a.s==b.s;})){
                        ++steady;done=true;break;
                    }
                    continue;
                }
                if(returns || old.size()<4 || !sim.tiles(old,now,shifts) || !connected(old)) continue;
                int both=any_of(old.begin(),old.end(),[&](Cell a){return a.s!=old[0].s;});
                if(both) ++mixed; else ++single;
                if(shown[both]++<12) {
                    hits<<"hit,"<<r.diag<<','<<r.self<<','<<r.low<<','<<r.high<<','<<r.hold<<','
                        <<seed<<','<<s<<','<<t<<','<<old.size()<<','<<both<<','<<shifts.size()<<','<<encode(old)<<'\n';
                }
                done=true;break;
            }
            if(done) {
                if (!full) break;
                observed=true;
            }
        }
    }
    hits<<"rule,"<<r.diag<<','<<r.self<<','<<r.low<<','<<r.high<<','<<r.hold<<','
        <<total<<','<<extinct<<','<<overflow<<','<<steady<<','<<mixed<<','<<single<<",\n";
    return hits.str();
}
} // namespace
int main(int argc,char** argv) {
    int start=argc>1?stoi(argv[1]):1, count=argc>2?stoi(argv[2]):256;
    int threads=argc>3?stoi(argv[3]):6;
    string mode=argc>4 ? argv[4] : "";
    bool returns=mode=="returns" || mode=="all-returns";
    bool full=mode=="all-hits" || mode=="all-returns";
    bool bands=argc>4 && string(argv[4])=="bands";
    if (threads<1 || threads>16 || count<1) return 2;
    vector<Rule> rules;
    for(int diag:{0,1,2,-1,-2}) for(int self=-4;self<=4;++self)
        for(int low=3;low<=2+2*abs(diag);++low) for(int high=low;high<=min(low+6,14);++high)
            for(int hold:{0,1,2}) rules.push_back({diag,self,low,high,hold});
    int blocks=(count+4095)/4096;
    vector<string> records(bands?size_t(2*blocks):rules.size());
    atomic<int> cursor{0};
    vector<thread> team;
    for(int i=0;i<threads;++i) team.emplace_back([&](){
        for(;;) {
            size_t j=cursor++;
            if(j>=records.size())return;
            if (bands) {
                int a=(int(j)%blocks)*4096;
                records[j]=scanBands(start+a,min(count-a,4096),int(j)>=blocks);
            } else records[j]=sweep(rules[j],start,count,returns,full);
        }
    });
    for(auto& w:team) w.join();
    for(auto& line:records) cout<<line;
}

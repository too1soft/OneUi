#include <oneui/mobile/remote_interaction.h>
#include <oneui/mobile/scroll_gesture.h>
#include <cassert>
#include <limits>
#include <vector>
using namespace oneui::mobile;
int main(){
    RemoteViewport viewport;viewport.setMaximumZoom(8);
    RemoteInteraction input;std::vector<RemoteMouseAction> sent;
    input.setSink([&](auto value){sent.push_back(value);});input.setZoomViewport(&viewport,{});
    input.setViewport({400,900},{2560,1440});input.setMode(RemoteTouchMode::Pan);viewport.fill();
    auto content=viewport.contentSize();assert(content.width>=400&&content.height>=900);
    assert(std::abs(content.width/content.height-2560.f/1440)<.001f);
    auto old=viewport.origin();
    input.pointer({1,RemoteTouchPhase::Down,{200,450},100});
    input.pointer({1,RemoteTouchPhase::Move,{260,450},150});
    input.pointer({1,RemoteTouchPhase::Up,{260,450},160});
    assert(sent.empty()&&std::abs(viewport.origin().x-old.x-60)<.01f);
    auto anchor=viewport.project({200,450});input.setViewport({800,400},{2560,1440});viewport.fill(true);
    auto current=viewport.project({400,200});assert(std::abs(current.x-1280)<.1f&&std::abs(anchor.y-current.y)<.1f); // New width fits exactly: x clamps to center.
    assert(viewport.contentSize().width>=800&&viewport.contentSize().height>=400);
    input.setViewport({400,900},{2560,1440});viewport.fill();
    auto target=viewport.project({220,460});
    input.pointer({1,RemoteTouchPhase::Down,{220,460},500});input.pointer({1,RemoteTouchPhase::Up,{220,460},530});
    assert(sent.size()==2&&sent[0].button==1&&sent[0].pressed&&!sent[1].pressed);
    assert(std::abs(sent[0].position.x-target.x)<.01f&&std::abs(sent[0].position.y-target.y)<.01f);
    sent.clear();input.armDrag();
    input.pointer({1,RemoteTouchPhase::Down,{200,450},1000});
    input.pointer({1,RemoteTouchPhase::Move,{230,460},1050});input.cancel();
    assert(sent.size()==3&&sent.front().pressed&&!sent.back().pressed&&sent.back().button==1);
    old=viewport.origin();sent.clear();
    input.pointer({1,RemoteTouchPhase::Down,{160,450},2000});input.pointer({2,RemoteTouchPhase::Down,{240,450},2001});
    input.pointer({1,RemoteTouchPhase::Move,{120,450},2010});input.pointer({2,RemoteTouchPhase::Move,{280,450},2011});
    input.pointer({1,RemoteTouchPhase::Up,{120,450},2020});input.pointer({2,RemoteTouchPhase::Up,{280,450},2021});
    assert(sent.empty()&&viewport.zoom()>6&&viewport.zoom()<=8);
    viewport.reset();sent.clear();input.pointer({1,RemoteTouchPhase::Down,{10,10},2500});input.pointer({1,RemoteTouchPhase::Up,{10,10},2530});assert(sent.empty());
    std::vector<float> wheel;ScrollGesture gesture([&](float value){wheel.push_back(value);});
    gesture.begin(100);gesture.move(80);gesture.move(-1000);gesture.cancel();gesture.move(120);
    assert(wheel.size()==2&&wheel[0]==60&&wheel[1]==120);
    gesture.begin(std::numeric_limits<float>::quiet_NaN());gesture.move(0);assert(wheel.size()==2);
    input.scroll(0,120);assert(sent.size()==1&&sent[0].scrollY==120);
    input.setEnabled(false);input.scroll(0,120);assert(sent.size()==1);
}

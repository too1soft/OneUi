#include "mobile/touch_scroll.h"
#include "oneui/controls/button.h"
#include "oneui/controls/reveal.h"
#include "oneui/layout/overlay_host.h"
#include "oneui/layout/stack.h"
#include "support/test_ui_context.h"
#include "support/recording_canvas.h"
#include <iostream>
#include <stdexcept>

using namespace oneui;
namespace {
void require(bool value,const char *message){if(!value)throw std::runtime_error(message);}
std::shared_ptr<ScrollView> list(int &clicks){
    auto body=std::make_shared<Stack>();
    for(int i=0;i<30;++i){auto row=std::make_shared<Button>(L"choice");row->setPreferredSize({0,56});row->setOnClick([&]{++clicks;});body->add(row);}
    auto scroll=std::make_shared<ScrollView>();scroll->setContent(body);scroll->setContentHeight(body->contentHeight());return scroll;
}
void exercise(){
    int clicks=0;auto background=list(clicks),foreground=list(clicks);
    auto root=std::make_shared<OverlayHost>();root->setContent(background);
    auto reveal=std::make_shared<Reveal>(foreground);reveal->setPreset(RevealPreset::Fade);
    root->addAnchoredOverlay(reveal,OverlayOptions::modal(),{320,400},{},1,2);
    test_support::TestUiContext ui(root);root->setFrame({0,0,400,800});root->layoutSubtree();
    test_support::RecordingCanvas canvas;root->paint(canvas);
    mobile::TouchScroll touch;
    auto pan=[&](Point at){
        OneUiMobilePointerV1 event{1,ONEUI_MOBILE_DOWN,ONEUI_MOBILE_TOUCH,at.x,at.y,1,1,0};
        event.primary=1;
        require(!touch.dispatch(root,event),"a down must retain the row's tap candidate");
        root->onMouseDown({at,MouseButton::Left});
        event.phase=ONEUI_MOBILE_MOVE;event.y-=70;
        bool moved=touch.dispatch(root,event);
        event.phase=ONEUI_MOBILE_UP;touch.dispatch(root,event);
        return moved;
    };
    auto frame=foreground->frame();
    require(frame.height>90&&foreground->maxScrollOffset()>0,"the modal fixture must contain a long scroll viewport");
    const Point touchPoint{frame.x+60,frame.y+frame.height*.75f};
    require(pan(touchPoint),"modal scroll was missing from touch traversal");
    require(foreground->scrollOffset()>=69&&background->scrollOffset()==0&&clicks==0,"modal pan leaked to background or clicked a row");
    require(!pan({10,150})&&background->scrollOffset()==0,"outside a modal must not scroll the background");
    auto blocker=std::make_shared<Button>(L"top layer");
    root->addAnchoredOverlay(blocker,OverlayOptions::modal(10),{320,400},{},1,2);root->paint(canvas);
    float offset=foreground->scrollOffset();
    require(!pan(touchPoint)&&foreground->scrollOffset()==offset,"non-scrolling top modal must block the lower scroll");
    blocker->setVisible(false);reveal->setVisible(false);
    require(pan({60,180})&&background->scrollOffset()>=69,"hidden overlays must release the background scroll");
}
}
int main(){try{exercise();}catch(const std::exception &error){std::cerr<<error.what()<<'\n';return 1;}
    std::cout<<"Modal touch scroll: foreground, outside barrier, layer order, cancellation and hidden release passed.\n";}

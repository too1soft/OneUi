#pragma once
#include <oneui/mobile/presentation.h>

namespace oneui::mobile {
// Readable message layout only; retention, transport and delivery semantics are
// owned by the consuming product. Width is measured before reserving line boxes.
inline std::shared_ptr<Stack> messageBubble(std::wstring text,std::wstring detail,bool outgoing,
                                          const ControlPalette &palette,float width,float scale){
    const float maximum=std::max(1.f,width*.86f),padding=14.f;
    auto message=pageText(std::move(text),16*scale,outgoing?
        (palette.ink.r>200?Color{20,35,65}:Color{255,255,255}):palette.ink,400,maximum-padding*2);
    const float bubbleWidth=std::min(maximum,std::max(68.f,message->naturalTextSize().width+padding*2));
    const float bubbleHeight=message->measure({bubbleWidth-padding*2,INFINITY}).height+padding*2;
    message->setPreferredSize({0,bubbleHeight-padding*2});
    auto column=std::make_shared<Stack>();column->setPadding({padding,padding,padding,padding});column->add(message);
    column->setPreferredSize({bubbleWidth,bubbleHeight});
    StyleBox style;style.background.color=outgoing?palette.tint:palette.surface;style.borderWidth=0;style.radius=14;
    column->setStyleBox(style);
    auto line=std::make_shared<Stack>(StackDirection::Row);line->setJustify(outgoing?StackJustify::End:StackJustify::Start);
    line->setPreferredSize({width,bubbleHeight});line->add(column);
    auto metadata=pageText(std::move(detail),12*scale,palette.secondary,400,width);
    metadata->setAlign(outgoing?TextAlign::Right:TextAlign::Left);metadata->setTabularNumbers(true);
    auto result=std::make_shared<Stack>();result->setGap(5);result->add(line);result->add(metadata);
    result->setPreferredSize({width,bubbleHeight+5+metadata->preferredSize().height});
    return result;
}
} // namespace oneui::mobile

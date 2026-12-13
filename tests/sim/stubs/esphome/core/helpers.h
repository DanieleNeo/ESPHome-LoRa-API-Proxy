#pragma once
namespace esphome {class HighFrequencyLoopRequester {public:static inline unsigned active=0;void start(){if(!started_){started_=true;++active;}}void stop(){if(started_){started_=false;--active;}}private:bool started_=false;};}

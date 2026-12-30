#include <assert.h>
#include "hw678_led.h"
int main(void) {
    hw678_led_t s={25,0,1320,420};
    assert(led_valid(s));
    assert(led_peak(s,-1,false)==4);
    assert(led_scale(80,4)==4 && led_scale(25,4)==1 && led_scale(0,4)==0);
    for(int p=0;p<=100;p++){
        s.percent=p;
        assert(led_unpack(led_pack(s)).percent==p);
        assert(led_peak(s,0,false)<=80);
        if(p>0){
            hw678_led_t prev=s;
            prev.percent--;
            assert(led_peak(prev,0,false)<=led_peak(s,0,false));
        }
    }
    assert(led_peak(s,10,false)==80);
    s.percent=25;
    s.mode=2;
    assert(led_dark(s,-1)&&led_dark(s,1320)&&led_dark(s,419));
    assert(!led_dark(s,1319)&&!led_dark(s,420));
    assert(led_peak(s,0,false)==0&&led_peak(s,0,true)==4);
    s.start=10;s.end=20;
    assert(!led_dark(s,9)&&led_dark(s,10)&&!led_dark(s,20));
    s.mode=1;
    assert(led_dark(s,700));
    s.end=s.start;assert(!led_valid(s));
    assert(!led_valid(led_unpack(0xffffffffu)));
    for(int i=0;i<3;i++){
        s=(hw678_led_t){25,i,1439,0};
        hw678_led_t t=led_unpack(led_pack(s));
        assert(t.mode==i&&t.percent==25&&t.start==1439&&t.end==0);
    }
}

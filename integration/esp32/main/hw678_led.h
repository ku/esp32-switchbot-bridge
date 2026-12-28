#pragma once
#include <stdint.h>
#include <stdbool.h>

// One NVS word. mode 0 follows status, 1 dark, 2 dark in the JST interval.
typedef struct { int percent,mode,start,end; } hw678_led_t;
static inline bool led_valid(hw678_led_t s){
 return s.percent>=0 && s.percent<=100 && s.mode>=0 && s.mode<=2 &&
        s.start>=0 && s.start<1440 && s.end>=0 && s.end<1440 && s.start!=s.end;
}
static inline uint32_t led_pack(hw678_led_t s){
 return (uint32_t)s.percent | ((uint32_t)s.mode<<7) |
        ((uint32_t)s.start<<9) | ((uint32_t)s.end<<20);
}
static inline hw678_led_t led_unpack(uint32_t n){
 return (hw678_led_t){n&127,(n>>7)&3,(n>>9)&2047,n>>20};
}
static inline bool led_dark(hw678_led_t s,int minute){
 if(s.mode==1 || !s.percent)return true;
 if(s.mode==0)return false;
 if(minute<0)return true; // Avoid a flash at night while time sync is pending.
 return s.start<s.end ? (minute>=s.start && minute<s.end)
                      : (minute>=s.start || minute<s.end);
}
static inline unsigned led_peak(hw678_led_t s,int minute,bool confirm){
 // Approximate perceptual scale relative to the old RGB peak of 80.
 // Precomputed round(80 * (p/100)^2.2), floor nonzero settings at one step.
 static const uint8_t levels[101]={0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,5,5,6,6,7,7,7,8,8,9,10,10,11,11,12,12,13,14,14,15,16,17,17,18,19,20,21,21,22,23,24,25,26,27,28,29,30,31,32,33,34,35,37,38,39,40,41,42,44,45,46,48,49,50,52,53,55,56,57,59,60,62,63,65,67,68,70,71,73,75,77,78,80};
 unsigned peak=led_dark(s,minute)?0:levels[s.percent];
 // Never silently acknowledge a physical confirmation while its cue is dark.
 return confirm && peak<4 ? 4 : peak;
}
static inline uint8_t led_scale(uint8_t value,unsigned peak){
 unsigned v=(value*peak+40)/80;
 return value && peak && !v ? 1 : v;
}
void hw678_led_init(void);
unsigned hw678_led_peak(bool confirm);

#include "stackchan/reply_playout.h"
using stackchan::ReplyPlayout;
static_assert(ReplyPlayout::prebuffer(true,true,true,0));
static_assert(!ReplyPlayout::prebuffer(false,true,true,0));
static_assert(!ReplyPlayout::prebuffer(true,false,true,0));
static_assert(!ReplyPlayout::prebuffer(true,true,false,119999));
static_assert(ReplyPlayout::prebuffer(true,true,false,120000));
static_assert(ReplyPlayout::conceal(true,1)==1);
static_assert(ReplyPlayout::conceal(true,2)==2);
static_assert(ReplyPlayout::conceal(true,3)==0);
static_assert(ReplyPlayout::conceal(true,UINT32_MAX)==0);
static_assert(ReplyPlayout::conceal(false,2)==0);
int main() {return 0;}

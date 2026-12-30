// Which of two equal songs is hidden (src/song_match.h): a co-op version is not.
#include <cstdio>
#include "song_match.h"
#include <cassert>
int main(){ using namespace song_match;
 std::vector<Entry> s{{1,1001,true,false,"YYZ","Rush"},{2,1001,true,true,"YYZ (Co-op)","Rush"},{3,1001,true,false,"YYZ","Rush"}};
 auto b=Better(s); assert(!b.count(1)&&!b.count(2)&&b.count(3));
 s.push_back({4,5,false,false,"YYZ","Rush"}); b=Better(s); assert(b.count(1)&&b.count(2)&&b.count(3)&&!b.count(4)); puts("match ok"); }

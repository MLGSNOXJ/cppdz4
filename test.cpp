#ifdef NDEBUG
#undef NDEBUG
#endif
#include "model.hpp"
#include <cassert>
#include <iostream>
#include <sstream>
int main() {
  for (int n : {3, 4, 6, 8})
    for (int loss : {0, 10, 30}) {
      Experiment e(n, 1400, loss, 42, 0);
      Board b;
      while (e.next(b)) {
      }
      cout << n << " " << loss << " " << e.limit << " " << b.a.size() << " "
           << fixed << setprecision(2) << b.percent() << endl;
      stringstream s;
      assert(b.save(s));
      Board copy;
      assert(copy.read(s));
      assert(copy.a.size() == b.a.size());
      assert(!b.fits(b.a.front()));
    }
  Board b;
  assert(b.place({Tile{4, {20, 20}, 0, 0, 1}}));
  Tiles v = {{4, {58, 19}}};
  b.snap(v, false, true);
  assert(b.place(v));
  assert(!b.place(v));
  assert(!b.place({Tile{4, {0, 0}}}));
  stringstream bad("UZOR1 1 5 0 0 0 0 0");
  assert(!b.read(bad) && b.a.size() == 2);
}

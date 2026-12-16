#pragma once
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <map>
#include <random>
#include <vector>
using namespace std;
constexpr double pi = 3.141592653589793, W = 1200, H = 800, S = 40;
struct Point2 {
  double x = 0, y = 0;
  Point2 operator+(Point2 b) const { return {x + b.x, y + b.y}; }
  Point2 operator-(Point2 b) const { return {x - b.x, y - b.y}; }
  Point2 rot(double a) const {
    return {x * cos(a) - y * sin(a), x * sin(a) + y * cos(a)};
  }
  double length() const { return hypot(x, y); }
};
struct Tile {
  int n = 4;
  Point2 p;
  unsigned color = 0;
  double angle = 0;
  int group = 0;
  bool sel = false;
  double ap() const { return S / 2 / tan(pi / n); }
  double area() const { return n * S * ap() / 2; }
  Point2 normal(int i) const {
    return Point2{0, -1}.rot(angle + 2 * pi * i / n);
  }
  Point2 vertex(int i) const {
    return Point2{-S / 2, -ap()}.rot(angle + 2 * pi * i / n);
  }
  bool contains(Point2 q) const {
    q = q - p;
    for (int i = 0; i < n; i++) {
      auto d = normal(i);
      if (q.x * d.x + q.y * d.y > ap() + 1e-6)
        return false;
    }
    return true;
  }
  bool inside() const {
    for (int i = 0; i < n; i++) {
      auto q = p + vertex(i);
      if (q.x < -1e-6 || q.y < -1e-6 || q.x > W + 1e-6 || q.y > H + 1e-6)
        return false;
    }
    return true;
  }
  bool separates(const Tile &b) const {
    for (int i = 0; i < n; i++) {
      auto d = normal(i);
      bool gap = true;
      for (int j = 0; j < b.n; j++) {
        auto v = b.p - p + b.vertex(j);
        if (v.x * d.x + v.y * d.y < ap() - 1e-6) {
          gap = false;
          break;
        }
      }
      if (gap)
        return true;
    }
    return false;
  }
  bool overlaps(const Tile &b) const {
    auto v = p - b.p;
    if (abs(v.x) > 105 || abs(v.y) > 105 ||
        v.length() >= S / 2 / sin(pi / n) + S / 2 / sin(pi / b.n))
      return false;
    return !separates(b) && !b.separates(*this);
  }
};
using Tiles = vector<Tile>;
struct Bounds {
  double l = 1e6, t = 1e6, r = -1e6, b = -1e6;
  Bounds(const Tiles &a) {
    for (auto &u : a)
      for (int i = 0; i < u.n; i++) {
        auto q = u.p + u.vertex(i);
        l = min(l, q.x);
        r = max(r, q.x);
        t = min(t, q.y);
        b = max(b, q.y);
      }
  }
  Point2 center() const { return {(l + r) / 2, (t + b) / 2}; }
};
struct Board {
  Tiles a;
  int serial = 0;
  double percent() const {
    double s = 0;
    for (auto &u : a)
      s += u.area();
    return 100 * s / (W * H);
  }
  Tiles selected() const {
    Tiles v;
    for (auto &u : a)
      if (u.sel)
        v.push_back(u);
    return v;
  }
  void clearSel() {
    for (auto &u : a)
      u.sel = false;
  }
  void eraseSel() {
    a.erase(remove_if(a.begin(), a.end(), [](auto &u) { return u.sel; }),
            a.end());
  }
  bool fits(const Tile &u, bool ignore = false) const {
    if (!u.inside())
      return false;
    for (auto &x : a)
      if (!(ignore && x.sel) && u.overlaps(x))
        return false;
    return true;
  }
  bool place(Tiles v, bool replace = false, bool fresh = false) {
    if (v.empty())
      return false;
    for (auto &u : v)
      if (!fits(u, replace))
        return false;
    if (replace)
      eraseSel();
    clearSel();
    map<int, int> ids;
    for (auto u : v) {
      if (fresh && u.group) {
        auto &id = ids[u.group];
        if (!id)
          id = ++serial;
        u.group = id;
      }
      u.sel = true;
      a.push_back(u);
    }
    return true;
  }
  void snap(Tiles &v, bool moving, bool orient) const {
    double best = 25;
    Point2 shift;
    double angle = v.front().angle;
    for (auto &u : v)
      for (auto &x : a) {
        if ((moving && x.sel) || (x.p - u.p).length() > 132)
          continue;
        for (int i = 0; i < x.n; i++) {
          auto d = x.normal(i);
          auto delta =
              x.p +
              Point2{0, -x.ap() - u.ap()}.rot(x.angle + 2 * pi * i / x.n) - u.p;
          double turn =
              remainder(atan2(d.x, -d.y) + pi - u.angle, 2 * pi / u.n);
          if (delta.length() < best && (orient || abs(turn) < 1e-6)) {
            best = delta.length();
            shift = delta;
            if (orient)
              angle = u.angle + turn;
          }
        }
      }
    for (auto &u : v)
      u.p = u.p + shift;
    if (orient)
      v.front().angle = angle;
  }
  bool save(ostream &f) const {
    f << "UZOR1 " << a.size() << '\n' << setprecision(17);
    for (auto &u : a)
      f << u.n << ' ' << u.p.x << ' ' << u.p.y << ' ' << u.color << ' '
        << u.angle << ' ' << u.group << '\n';
    return bool(f.flush());
  }
  bool read(istream &f) {
    Board b;
    string h;
    int count;
    if (!(f >> h >> count) || h != "UZOR1" || count < 0 || count > 1400)
      return false;
    while (count--) {
      Tile u;
      if (!(f >> u.n >> u.p.x >> u.p.y >> u.color >> u.angle >> u.group) ||
          (u.n != 3 && u.n != 4 && u.n != 6 && u.n != 8) ||
          u.color > 0xffffff || u.group < 0 || u.group > 10000000 ||
          !isfinite(u.angle) || abs(u.angle) > 1e6 || !isfinite(u.p.x) ||
          !isfinite(u.p.y) || !b.fits(u))
        return false;
      b.serial = max(b.serial, u.group);
      b.a.push_back(u);
    }
    if (f >> h)
      return false;
    *this = move(b);
    return true;
  }
};
// Periodic lattice relative to the original tile
Tiles lattice(Tile u, bool fillCorners) {
  Tiles out;
  double h = sqrt(3.) * S / 2, d = 2 * u.ap();
  for (int j = -50; j <= 50; j++)
    for (int i = -50; i <= 50; i++) {
      auto add = [&](double x, double y, int n, double turn) {
        Tile t{n, u.p + Point2{x, y}.rot(u.angle), u.color, u.angle + turn};
        if (t.inside())
          out.push_back(t);
      };
      if (u.n == 3) {
        add(i * S + (j % 2) * S / 2, j * h, 3, 0);
        add(i * S + (j % 2) * S / 2 + S / 2, j * h + h / 3, 3, pi);
      } else if (u.n == 6)
        add(i * 1.5 * S, j * d + (i % 2) * d / 2, 6, 0);
      else {
        add(i * d, j * d, u.n, 0);
        if (fillCorners && u.n == 8)
          add((i + .5) * d, (j + .5) * d, 4, pi / 4);
      }
    }
  sort(out.begin(), out.end(), [](auto &a, auto &b) {
    return llround(a.p.y * 1e7) == llround(b.p.y * 1e7) ? a.p.x < b.p.x
                                                        : a.p.y < b.p.y;
  });
  return out;
}
struct Experiment {
  Tiles plan;
  int step = 0, limit, skip;
  mt19937 rng;
  Experiment(int n, int steps, int loss, int seed, unsigned color)
      : limit(steps), skip(loss), rng(seed) {
    Tile u{n, {n == 6 ? S : S / 2, 0}, color};
    u.p.y = u.ap();
    if (n == 8)
      u.p.x = u.ap();
    plan = lattice(u, true);
    limit = min(limit, int(plan.size()));
  }
  bool next(Board &b) {
    if (step >= limit)
      return false;
    auto t = plan[step++];
    if (rng() < skip * 4294967296.0 / 100)
      return true;
    if (rng() % 2)
      t.color = 0x40b5ed;
    b.a.push_back(t);
    return true;
  }
};

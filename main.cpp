#define NOMINMAX
#include <windows.h>

#include "model.hpp"
#include <deque>
#include <filesystem>
#include <memory>
#include <windowsx.h>
constexpr unsigned teal = RGB(14, 120, 112), ink = RGB(26, 44, 62),
                   paper = RGB(237, 242, 245);
unsigned palette[] = {teal,
                      RGB(34, 66, 103),
                      RGB(88, 158, 198),
                      RGB(137, 197, 173),
                      RGB(242, 185, 69),
                      RGB(211, 91, 67),
                      RGB(149, 85, 125),
                      RGB(248, 227, 188)};
int shapes[] = {4, 3, 6, 8};
Tiles clipboardTiles;
int windowsCount = 0;
struct Editor;
Editor *newWindow();
struct Button {
  RECT rect;
  int id;
};
struct Editor {
  HWND w, fields[4];
  HFONT font, bold;
  Board board;
  deque<Board> undo;
  unique_ptr<Experiment> exp;
  vector<Button> buttons;
  int width = 0, height = 0, mode = 1, n = 4;
  double zoom = 1, scale = 1, ox = 0, oy = 0, angle = 0;
  Point2 pan, start, mouse;
  Tiles preview;
  bool moving = false, panning = false, dirty = false, valid = true,
       running = false;
  unsigned color = teal;
  wstring msg = L"Щёлкните на поле, чтобы добавить плитку";
  void refresh() { InvalidateRect(w, nullptr, FALSE); }
  void note(wstring s) {
    msg = s;
    refresh();
  }
  void saveState() {
    undo.push_back(board);
    if (undo.size() > 40)
      undo.pop_front();
    dirty = true;
  }
  void cancel() {
    moving = panning = false;
    preview.clear();
    if (GetCapture() == w)
      ReleaseCapture();
  }
  void layout() {
    RECT r;
    GetClientRect(w, &r);
    width = r.right;
    height = r.bottom;
    scale = max(.05, min((width - 298) / W, (height - 112) / H)) * zoom;
    double a = (width - 258 - W * scale) / 2, b = (height - 72 - H * scale) / 2;
    pan.x = clamp(pan.x, min(0., a - 20), max(0., 20 - a));
    pan.y = clamp(pan.y, min(0., b - 20), max(0., 20 - b));
    ox = 258 + a + pan.x;
    oy = 36 + b + pan.y;
  }
  POINT screen(Point2 p) {
    return {LONG(round(ox + p.x * scale)), LONG(round(oy + p.y * scale))};
  }
  Point2 world(Point2 p) { return {(p.x - ox) / scale, (p.y - oy) / scale}; }
  void init() {
    font = CreateFontW(-15, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 5, 0,
                       L"Segoe UI");
    bold = CreateFontW(-16, 0, 0, 0, 700, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 5, 0,
                       L"Segoe UI");
    const wchar_t *vals[] = {L"1400", L"10", L"42", L"20"};
    for (int i = 0; i < 4; i++) {
      fields[i] = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", vals[i],
                                  WS_CHILD | WS_VISIBLE | ES_NUMBER | ES_CENTER,
                                  16 + 58 * i, 508, 52, 26, w,
                                  (HMENU)(INT_PTR)(100 + i), nullptr, nullptr);
      SendMessage(fields[i], WM_SETFONT, (WPARAM)font, TRUE);
      SendMessage(fields[i], EM_SETLIMITTEXT, 6, 0);
    }
    HMENU bar = CreateMenu();
    auto menu = [&](const wchar_t *label,
                    initializer_list<pair<int, const wchar_t *>> items) {
      auto m = CreatePopupMenu();
      for (auto x : items)
        AppendMenu(m, MF_STRING, x.first, x.second);
      AppendMenu(bar, MF_POPUP, (UINT_PTR)m, label);
    };
    menu(L"Файл", {{1, L"Новое окно\tCtrl+N"},
                   {2, L"Открыть в новом окне…\tCtrl+O"},
                   {3, L"Сохранить как…\tCtrl+S"},
                   {4, L"Закрыть"}});
    menu(L"Правка", {{5, L"Отменить\tCtrl+Z"},
                     {6, L"Выделить всё\tCtrl+A"},
                     {7, L"Копировать\tCtrl+C"},
                     {8, L"Вставить по щелчку\tCtrl+V"},
                     {9, L"Удалить\tDel"},
                     {10, L"Сгруппировать\tCtrl+G"},
                     {11, L"Разгруппировать"},
                     {12, L"Повернуть на 15°\tR"},
                     {13, L"Залить цветом"},
                     {14, L"Повторить на поле"},
                     {15, L"Очистить поле"}});
    menu(L"Вид",
         {{16, L"Вписать поле"}, {17, L"Увеличить"}, {18, L"Уменьшить"}});
    AppendMenu(bar, MF_STRING, 19, L"Справка");
    SetMenu(w, bar);
  }
  bool file(bool writing) {
    wchar_t path[4096] = {};
    OPENFILENAME of{};
    of.lStructSize = sizeof(of);
    of.hwndOwner = w;
    of.lpstrFile = path;
    of.nMaxFile = 4096;
    of.lpstrDefExt = L"uzor";
    of.lpstrFilter = L"Орнаменты (*.uzor)\0*.uzor\0\0";
    of.lpstrTitle = writing ? L"Сохранить орнамент" : L"Открыть орнамент";
    of.Flags = OFN_NOCHANGEDIR | OFN_EXPLORER |
               (writing ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (!(writing ? GetSaveFileName(&of) : GetOpenFileName(&of)))
      return false;
    filesystem::path p(path);
    Editor *dest = this;
    if (writing) {
      ofstream f(p);
      if (!board.save(f)) {
        note(L"Ошибка записи файла");
        return false;
      }
      dirty = false;
      note(L"Орнамент сохранён");
    } else {
      Board b;
      ifstream f(p);
      if (!b.read(f)) {
        note(L"Не удалось прочитать орнамент. Проверьте файл");
        return false;
      }
      dest = newWindow();
      if (!dest)
        return false;
      dest->board = move(b);
      dest->mode = 0;
      dest->note(L"Орнамент открыт");
    }
    SetWindowText(dest->w, (p.filename().wstring() + L"   •   Узор").c_str());
    return true;
  }
  void repeat(Tiles v) {
    Board b = board;
    size_t old = b.a.size();
    if (v.size() == 1) {
      for (auto t : lattice(v[0], false))
        if (b.fits(t))
          b.a.push_back(t);
    } else {
      Bounds box(v);
      double dx = box.r - box.l, dy = box.b - box.t;
      for (int j = -int(H / dy); j <= int(H / dy); j++)
        for (int i = -int(W / dx); i <= int(W / dx); i++) {
          if (!i && !j)
            continue;
          Tiles copy = v;
          bool ok = true;
          for (auto &u : copy) {
            u.p = u.p + Point2{i * dx, j * dy};
            if (!b.fits(u)) {
              ok = false;
              break;
            }
          }
          if (ok) {
            ++b.serial;
            for (auto u : copy) {
              u.sel = false;
              u.group = b.serial;
              b.a.push_back(u);
            }
          }
        }
    }
    if (old != b.a.size()) {
      saveState();
      board = move(b);
    }
    note(L"Добавлено плиток: " + to_wstring(board.a.size() - old));
  }
  void stop() {
    KillTimer(w, 1);
    running = false;
  }
  void command(int id) {
    cancel();
    SetFocus(w);
    if (running && id != 21 && id != 22) {
      note(L"Сначала остановите опыт");
      return;
    }
    auto v = board.selected();
    if (id >= 9 && id <= 14 && v.empty()) {
      note(L"Сначала выделите плитку или группу");
      return;
    }
    if (id >= 30 && id < 34) {
      n = shapes[id - 30];
      angle = 0;
      mode = 1;
      note(L"Укажите место на поле. Клавиша R поворачивает плитку");
      return;
    }
    if (id >= 40 && id < 48) {
      color = palette[id - 40];
      note(L"Цвет выбран. Для выделенных плиток нажмите «Залить»");
      return;
    }
    switch (id) {
    case 1:
      newWindow();
      break;
    case 2:
      file(false);
      break;
    case 3:
      file(true);
      break;
    case 4:
      SendMessage(w, WM_CLOSE, 0, 0);
      return;
    case 5:
      if (!undo.empty()) {
        board = move(undo.back());
        undo.pop_back();
        dirty = true;
        exp.reset();
        note(L"Действие отменено");
      }
      break;
    case 6:
      mode = 0;
      for (auto &t : board.a)
        t.sel = true;
      break;
    case 7:
      if (!v.empty()) {
        clipboardTiles = v;
        note(L"Скопировано плиток: " + to_wstring(v.size()));
      } else
        note(L"Нет выделения");
      break;
    case 8:
      if (clipboardTiles.empty())
        note(L"Сначала скопируйте фрагмент");
      else {
        mode = 2;
        note(L"Щёлкните на поле для вставки");
      }
      break;
    case 9:
      saveState();
      board.eraseSel();
      break;
    case 10:
    case 11:
    case 13:
      saveState();
      if (id == 10)
        ++board.serial;
      for (auto &u : board.a)
        if (u.sel) {
          if (id == 13)
            u.color = color;
          else
            u.group = id == 10 ? board.serial : 0;
        }
      note(id == 10   ? L"Группа создана"
           : id == 11 ? L"Группа разобрана"
                      : L"Цвет изменён");
      break;
    case 12: {
      auto c = v.size() == 1 ? v.front().p : Bounds(v).center();
      for (auto &u : v) {
        u.p = c + (u.p - c).rot(pi / 12);
        u.angle += pi / 12;
      }
      Board b = board;
      if (b.place(v, true)) {
        saveState();
        board = move(b);
        note(L"Поворот на 15°");
      } else
        note(L"Для поворота нужно больше места");
      break;
    }
    case 14:
      repeat(v);
      break;
    case 15:
      saveState();
      board = {};
      exp.reset();
      break;
    case 16:
      zoom = 1;
      pan = {};
      break;
    case 17:
    case 18:
      zoom = clamp(zoom * (id == 17 ? 1.25 : .8), 1., 6.);
      break;
    case 19:
      MessageBox(
          w,
          L"Выберите форму и щёлкните на поле. У ребра соседней плитки "
          L"действует привязка. Alt отключает её.\n\nВ режиме выбора "
          L"перетащите плитку мышью. Shift добавляет к выделению или исключает "
          L"из него. Правая кнопка включает выбор.\n\nКолесо меняет масштаб. "
          L"Для прокрутки тяните поле средней кнопкой.\n\nОпыт заменяет поле. "
          L"Один шаг — одна позиция. Пропуск задаётся в процентах, зерно "
          L"задаёт последовательность случайных чисел. Ctrl+Z возвращает "
          L"предыдущее поле.",
          L"Как работать с узором", MB_OK);
      break;
    case 20:
      mode = 0;
      note(L"Выбор и перенос   •   Shift для нескольких плиток");
      break;
    case 21: {
      if (running) {
        stop();
        note(L"Опыт остановлен");
        break;
      }
      int a[4];
      for (int i = 0; i < 4; i++) {
        BOOL ok;
        a[i] = GetDlgItemInt(w, 100 + i, &ok, FALSE);
        if (!ok) {
          note(L"Заполните все параметры");
          return;
        }
      }
      if (a[0] < 1 || a[0] > 1400 || a[1] > 100 || a[3] < 10 || a[3] > 2000) {
        note(L"Шаги 1–1400, пропуск 0–100%, интервал 10–2000 мс");
        return;
      }
      saveState();
      board = {};
      exp = make_unique<Experiment>(n, a[0], a[1], a[2], color);
      mode = 0;
      running = true;
      SetTimer(w, 1, a[3], nullptr);
      note(L"Идёт укладка");
      break;
    }
    case 22:
      if (running) {
        while (exp->next(board)) {
        }
        stop();
        note(L"Опыт завершён");
      }
      break;
    case 23:
      mode = 1;
      note(L"Укажите место на поле");
      break;
    case 24: {
      static COLORREF custom[16];
      CHOOSECOLOR cc{};
      cc.lStructSize = sizeof(cc);
      cc.hwndOwner = w;
      cc.rgbResult = color;
      cc.lpCustColors = custom;
      cc.Flags = CC_RGBINIT | CC_FULLOPEN;
      if (ChooseColor(&cc))
        color = cc.rgbResult;
      break;
    }
    }
    refresh();
  }
  void hover(Point2 p) {
    preview.clear();
    if (running || p.x < 258 || p.y < 36 || p.y > height - 36)
      return;
    auto q = world(p);
    if (moving) {
      preview = board.selected();
      for (auto &u : preview)
        u.p = u.p + q - start;
    } else if (mode == 1)
      preview = {{n, q, color, angle}};
    else if (mode == 2) {
      preview = clipboardTiles;
      auto c = Bounds(preview).center();
      for (auto &u : preview)
        u.p = u.p + q - c;
    }
    if (preview.empty())
      return;
    if (!(GetKeyState(VK_MENU) & 0x8000))
      board.snap(preview, moving, !moving && mode == 1);
    valid = true;
    for (auto &u : preview)
      if (!board.fits(u, moving)) {
        valid = false;
        break;
      }
  }
  void commit() {
    if (valid && !preview.empty()) {
      saveState();
      board.place(preview, moving, mode == 2);
      if (mode == 2)
        mode = 0;
      note(L"Готово");
    } else
      note(L"Нет места. Проверьте границы и соседние плитки");
    cancel();
    refresh();
  }
  void click(Point2 p, bool shift) {
    for (auto &b : buttons)
      if (PtInRect(&b.rect, {LONG(p.x), LONG(p.y)})) {
        command(b.id);
        return;
      }
    if (running || p.x < 258 || p.y < 36 || p.y > height - 36)
      return;
    if (mode) {
      hover(p);
      commit();
      return;
    }
    start = world(p);
    for (auto &u : board.a)
      if (u.contains(start)) {
        bool value = !shift || !u.sel;
        if (!shift && !u.sel)
          board.clearSel();
        for (auto &x : board.a)
          if (&x == &u || (u.group && x.group == u.group))
            x.sel = value;
        if (value && !shift) {
          moving = true;
          SetCapture(w);
        }
        refresh();
        return;
      }
    board.clearSel();
    refresh();
  }
  void paint() {
    PAINTSTRUCT ps;
    auto dc = BeginPaint(w, &ps);
    layout();
    auto h = CreateCompatibleDC(dc);
    auto bm = CreateCompatibleBitmap(dc, width, height);
    auto old = SelectObject(h, bm);
    SetBkMode(h, TRANSPARENT);
    buttons.clear();
    auto fill = [&](RECT r, unsigned c) {
      SetDCBrushColor(h, c);
      FillRect(h, &r, (HBRUSH)GetStockObject(DC_BRUSH));
    };
    auto label = [&](RECT r, wstring s, unsigned c = ink, bool strong = false,
                     bool center = false) {
      SelectObject(h, strong ? bold : font);
      SetTextColor(h, c);
      DrawText(h, s.c_str(), -1, &r,
               DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS |
                   (center ? DT_CENTER : DT_LEFT));
    };
    auto button = [&](int id, int x, int y, int dx, int dy, wstring s,
                      bool active = false) {
      RECT r{x, y, x + dx, y + dy};
      buttons.push_back({r, id});
      fill(r, active ? teal : paper);
      label(r, s, active ? 0xffffff : ink, false, true);
    };
    fill({0, 0, width, height}, paper);
    fill({0, 0, 258, height}, 0xffffff);
    label({16, 6, 240, 40}, L"УЗОР   /   Мастерская", teal, true);
    button(23, 16, 46, 110, 34, L"Укладка", mode == 1);
    button(20, 132, 46, 110, 34, L"Выбор", mode == 0);
    label({16, 88, 245, 114}, L"Форма", ink, true);
    auto polygon = [&](Tile u, POINT p, double k, unsigned c, unsigned edge,
                       int weight) {
      POINT pts[8];
      for (int i = 0; i < u.n; i++) {
        auto v = u.vertex(i);
        pts[i] = {p.x + LONG(round(v.x * k)), p.y + LONG(round(v.y * k))};
      }
      auto pen = CreatePen(PS_SOLID, weight, edge);
      auto prev = SelectObject(h, pen);
      SelectObject(h, GetStockObject(DC_BRUSH));
      SetDCBrushColor(h, c);
      Polygon(h, pts, u.n);
      SelectObject(h, prev);
      DeleteObject(pen);
    };
    for (int i = 0; i < 4; i++) {
      int x = 16 + i * 58;
      bool on = n == shapes[i];
      button(30 + i, x, 118, 52, 48, L"", on);
      Tile u{shapes[i]};
      auto c = on ? 0xffffff : teal;
      polygon(u, {x + 26, 142}, 14 * sin(pi / u.n) / 20, c, c, 1);
    }
    label({16, 176, 235, 202}, L"Цвет", ink, true);
    for (int i = 0; i < 8; i++) {
      int x = 16 + i * 29;
      RECT r{x, 207, x + 24, 233};
      buttons.push_back({r, 40 + i});
      if (color == palette[i]) {
        fill(r, ink);
        InflateRect(&r, -2, -2);
        fill(r, 0xffffff);
        InflateRect(&r, -2, -2);
      }
      fill(r, palette[i]);
    }
    button(24, 16, 242, 110, 30, L"Палитра…");
    button(13, 132, 242, 110, 30, L"Залить");
    fill({20, 247, 26, 267}, color);
    label({16, 284, 238, 310}, L"Выделение", ink, true);
    button(10, 16, 316, 110, 32, L"В группу");
    button(11, 132, 316, 110, 32, L"Разобрать");
    button(12, 16, 354, 110, 32, L"Поворот 15°");
    button(9, 132, 354, 110, 32, L"Удалить");
    button(14, 16, 392, 226, 34, L"Повторить на поле");
    label({16, 443, 238, 474}, L"Эксперимент", ink, true);
    const wchar_t *names[] = {L"Шаги", L"Проп. %", L"Зерно", L"мс"};
    for (int i = 0; i < 4; i++)
      label({12 + i * 58, 476, 70 + i * 58, 505}, names[i], ink, false, true);
    button(21, 16, 546, 110, 34, running ? L"Стоп" : L"Начать", true);
    button(22, 132, 546, 110, 34, L"До конца");
    if (exp)
      label({16, 585, 246, 614},
            L"Шаг " + to_wstring(exp->step) + L" из " + to_wstring(exp->limit),
            teal, true);
    label({278, 0, width - 108, 36}, L"Поле  1200 × 800     /     Сторона  40",
          ink, true);
    button(16, width - 106, 2, 100, 32, to_wstring(int(zoom * 100)) + L" %");
    int state = SaveDC(h);
    IntersectClipRect(h, 258, 36, width, height - 36);
    auto a = screen({}), b = screen({W, H});
    fill({a.x, a.y, b.x, b.y}, 0xffffff);
    for (int i = 0; i <= 1200; i += 40)
      for (int j = 0; j <= 800; j += 40) {
        auto p = screen({double(i), double(j)});
        SetPixelV(h, p.x, p.y, RGB(190, 205, 215));
      }
    for (auto &u : board.a)
      polygon(u, screen(u.p), scale, u.color, u.sel ? ink : 0xffffff,
              u.sel ? 3 : 1);
    for (auto &u : preview)
      polygon(u, screen(u.p), scale, valid ? u.color : RGB(255, 191, 185),
              valid ? teal : RGB(200, 40, 40), 2);
    RestoreDC(h, state);
    fill({258, height - 36, width, height}, ink);
    wchar_t stats[128];
    swprintf(stats, 128, L"Плиток: %zu    Выбрано: %zu    %.2f %%",
             board.a.size(), board.selected().size(), board.percent());
    label({270, height - 36, 545, height}, stats, 0xffffff);
    label({550, height - 36, width - 8, height}, msg, 0xffffff);
    BitBlt(dc, 0, 0, width, height, h, 0, 0, SRCCOPY);
    SelectObject(h, old);
    DeleteObject(bm);
    DeleteDC(h);
    EndPaint(w, &ps);
  }
  LRESULT handle(UINT m, WPARAM k, LPARAM l) {
    Point2 p{double(GET_X_LPARAM(l)), double(GET_Y_LPARAM(l))};
    switch (m) {
    case WM_CREATE:
      init();
      windowsCount++;
      return 0;
    case WM_GETMINMAXINFO:
      ((MINMAXINFO *)l)->ptMinTrackSize = {930, 680};
      return 0;
    case WM_COMMAND:
      if (!l)
        command(LOWORD(k));
      return 0;
    case WM_PAINT:
      paint();
      return 0;
    case WM_SIZE:
      layout();
      refresh();
      return 0;
    case WM_TIMER:
      if (running) {
        exp->next(board);
        if (exp->step >= exp->limit) {
          stop();
          note(L"Опыт завершён");
        }
        refresh();
      }
      return 0;
    case WM_MOUSEWHEEL:
      if (!running)
        command(GET_WHEEL_DELTA_WPARAM(k) > 0 ? 17 : 18);
      return 0;
    case WM_MBUTTONDOWN:
      cancel();
      panning = true;
      mouse = p;
      SetCapture(w);
      return 0;
    case WM_MBUTTONUP:
      cancel();
      return 0;
    case WM_RBUTTONDOWN:
      command(20);
      return 0;
    case WM_LBUTTONDOWN:
      SetFocus(w);
      click(p, k & MK_SHIFT);
      return 0;
    case WM_LBUTTONUP:
      if (moving) {
        if ((world(p) - start).length() > 2) {
          hover(p);
          commit();
        } else
          cancel();
        refresh();
      }
      return 0;
    case WM_MOUSEMOVE:
      if (panning) {
        pan = pan + p - mouse;
        mouse = p;
        layout();
      } else
        hover(p);
      refresh();
      return 0;
    case WM_KEYDOWN:
      if (k == VK_ESCAPE)
        command(20);
      if (k == VK_DELETE)
        command(9);
      if (k == 'R') {
        if (mode == 1) {
          angle += pi / 12;
          POINT pt;
          GetCursorPos(&pt);
          ScreenToClient(w, &pt);
          hover({double(pt.x), double(pt.y)});
          refresh();
        } else
          command(12);
      }
      return 0;
    case WM_CLOSE:
      stop();
      if (dirty) {
        int r = MessageBox(w, L"Сохранить изменения перед закрытием?", L"Узор",
                           MB_YESNOCANCEL | MB_ICONQUESTION);
        if (r == IDCANCEL || (r == IDYES && !file(true)))
          return 0;
      }
      DestroyWindow(w);
      return 0;
    case WM_DESTROY:
      DeleteObject(font);
      DeleteObject(bold);
      if (!--windowsCount)
        PostQuitMessage(0);
      return 0;
    }
    return DefWindowProc(w, m, k, l);
  }
};
LRESULT CALLBACK proc(HWND w, UINT m, WPARAM k, LPARAM l) {
  auto e = (Editor *)GetWindowLongPtr(w, GWLP_USERDATA);
  if (m == WM_NCCREATE) {
    e = new Editor;
    e->w = w;
    SetWindowLongPtr(w, GWLP_USERDATA, (LONG_PTR)e);
  }
  if (!e)
    return DefWindowProc(w, m, k, l);
  auto r = e->handle(m, k, l);
  if (m == WM_NCDESTROY) {
    SetWindowLongPtr(w, GWLP_USERDATA, 0);
    delete e;
  }
  return r;
}
Editor *newWindow() {
  static int seq = 0;
  auto w =
      CreateWindow(L"UzorEditor",
                   (L"Орнамент " + to_wstring(++seq) + L"   •   Узор").c_str(),
                   WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT,
                   CW_USEDEFAULT, min(1200, GetSystemMetrics(SM_CXSCREEN)),
                   min(820, GetSystemMetrics(SM_CYSCREEN) - 50), nullptr,
                   nullptr, GetModuleHandle(nullptr), nullptr);
  ShowWindow(w, SW_SHOW);
  return (Editor *)GetWindowLongPtr(w, GWLP_USERDATA);
}
int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, LPWSTR, int) {
  WNDCLASS wc{};
  wc.hInstance = hi;
  wc.lpszClassName = L"UzorEditor";
  wc.lpfnWndProc = proc;
  wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  RegisterClass(&wc);
  if (!newWindow())
    return 1;
  MSG m;
  while (GetMessage(&m, nullptr, 0, 0) > 0) {
    if (m.message == WM_KEYDOWN && (GetKeyState(VK_CONTROL) & 0x8000)) {
      map<int, int> keys = {{'N', 1}, {'O', 2}, {'S', 3}, {'Z', 5},
                            {'A', 6}, {'C', 7}, {'V', 8}, {'G', 10}};
      if (keys.count(m.wParam)) {
        SendMessage(GetAncestor(m.hwnd, GA_ROOT), WM_COMMAND, keys[m.wParam],
                    0);
        continue;
      }
    }
    TranslateMessage(&m);
    DispatchMessage(&m);
  }
  return 0;
}

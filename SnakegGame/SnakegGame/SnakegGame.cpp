// SnakegGame.cpp : Ce fichier contient la fonction 'main'. L'exécution du programme commence et se termine à cet endroit.
//
// SnakeWin32.cpp
// Single-file Win32 Snake game using:
// - OOP (Snake, Food, Game)
// - Singleton factory (GameFactory)
// - std::vector for snake body
// - std::thread + std::atomic for game loop and direction
// - Win32 GDI rendering

#include <windows.h>
#include <vector>
#include <thread>
#include <atomic>
#include <mutex>
#include <random>
#include <chrono>
#include <string>
#include <memory>
#include <sstream>
#include  <iostream>

using namespace std::chrono_literals;

// --------------------- Forward declarations ---------------------
LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);

// --------------------- Constants ---------------------
constexpr int CELL_SIZE = 20;       // pixel size of each cell
constexpr int GRID_COLS = 30;       // width in cells
constexpr int GRID_ROWS = 20;       // height in cells
constexpr int WINDOW_MARGIN = 8;    // extra margin for window frame
constexpr int START_LENGTH = 5;     // initial snake length
constexpr int BASE_SPEED_MS = 120;  // base update interval (lower is faster)
constexpr int SPEED_DECREMENT = 8;  // speed increase per food
constexpr int MAX_SPEED_MS = 30;    // minimum interval, i.e. max speed

// Directions
enum class Dir : int {
    Up = 0,
    Right = 1,
    Down = 2,
    Left = 3
};

// --------------------- Utility ---------------------
static inline int Wrap(int v, int max) {
    if (v < 0) return max - 1;
    if (v >= max) return 0;
    return v;
}

// --------------------- GameObject + Food ---------------------
struct GameObject {
    virtual ~GameObject() = default;
    virtual void draw(HDC hdc) = 0;
};

class Food : public GameObject {
public:
    POINT pos;
    Food(int x = 0, int y = 0) { pos.x = x; pos.y = y; }

    void draw(HDC hdc) override {
        RECT r{
            pos.x * CELL_SIZE + 1,
            pos.y * CELL_SIZE + 1,
            pos.x * CELL_SIZE + CELL_SIZE - 1,
            pos.y * CELL_SIZE + CELL_SIZE - 1
        };
        // draw a filled ellipse (apple)
        HBRUSH brush = CreateSolidBrush(RGB(200, 40, 40));
        HBRUSH old = (HBRUSH)SelectObject(hdc, brush);
        Ellipse(hdc, r.left, r.top, r.right, r.bottom);
        SelectObject(hdc, old);
        DeleteObject(brush);
    }
};

// --------------------- Singleton Factory ---------------------
class GameFactory {
private:
    GameFactory() = default;
public:
    GameFactory(const GameFactory&) = delete;
    GameFactory& operator=(const GameFactory&) = delete;

    static GameFactory& instance() {
        static GameFactory gf;
        return gf;
    }

    std::unique_ptr<Food> createFood(int x, int y) {
        return std::make_unique<Food>(x, y);
    }
};

// --------------------- Snake ---------------------
class Snake {
private:
    std::vector<POINT> body; // head at index 0
    std::mutex mtx;         // protects body
public:
    Snake() {
        reset();
    }

    void reset() {
        std::lock_guard<std::mutex> lk(mtx);
        body.clear();
        int startX = GRID_COLS / 2;
        int startY = GRID_ROWS / 2;
        for (int i = 0; i < START_LENGTH; ++i) {
            body.push_back(POINT{ startX - i, startY });
        }
    }

    std::vector<POINT> snapshot() {
        std::lock_guard<std::mutex> lk(mtx);
        return body;
    }

    POINT head() {
        std::lock_guard<std::mutex> lk(mtx);
        return body.front();
    }

    void move(Dir d, bool grow = false) {
        std::lock_guard<std::mutex> lk(mtx);
        POINT h = body.front();
        POINT nh = h;
        switch (d) {
        case Dir::Up:    nh.y = Wrap(h.y - 1, GRID_ROWS); break;
        case Dir::Right: nh.x = Wrap(h.x + 1, GRID_COLS); break;
        case Dir::Down:  nh.y = Wrap(h.y + 1, GRID_ROWS); break;
        case Dir::Left:  nh.x = Wrap(h.x - 1, GRID_COLS); break;
        }
        body.insert(body.begin(), nh);
        if (!grow) body.pop_back();
    }

    bool checkCollisionWithSelf() {
        std::lock_guard<std::mutex> lk(mtx);
        if (body.size() < 5) return false;
        POINT h = body.front();
        for (size_t i = 1; i < body.size(); ++i) {
            if (body[i].x == h.x && body[i].y == h.y) return true;
        }
        return false;
    }

    bool occupies(int x, int y) {
        std::lock_guard<std::mutex> lk(mtx);
        for (auto& p : body) if (p.x == x && p.y == y) return true;
        return false;
    }

    int length() {
        std::lock_guard<std::mutex> lk(mtx);
        return (int)body.size();
    }

    void draw(HDC hdc) {
        // draw each cell rectangle for the snake
        std::vector<POINT> snap = snapshot();
        // head
        if (!snap.empty()) {
            RECT r{
                snap[0].x * CELL_SIZE + 1,
                snap[0].y * CELL_SIZE + 1,
                snap[0].x * CELL_SIZE + CELL_SIZE - 1,
                snap[0].y * CELL_SIZE + CELL_SIZE - 1
            };
            HBRUSH brush = CreateSolidBrush(RGB(30, 160, 30));
            HBRUSH old = (HBRUSH)SelectObject(hdc, brush);
            Rectangle(hdc, r.left, r.top, r.right, r.bottom);
            SelectObject(hdc, old);
            DeleteObject(brush);
        }
        // body
        HBRUSH brushBody = CreateSolidBrush(RGB(80, 220, 80));
        HBRUSH oldBody = (HBRUSH)SelectObject(hdc, brushBody);
        for (size_t i = 1; i < snap.size(); ++i) {
            RECT r{
                snap[i].x * CELL_SIZE + 2,
                snap[i].y * CELL_SIZE + 2,
                snap[i].x * CELL_SIZE + CELL_SIZE - 2,
                snap[i].y * CELL_SIZE + CELL_SIZE - 2
            };
            Rectangle(hdc, r.left, r.top, r.right, r.bottom);
        }
        SelectObject(hdc, oldBody);
        DeleteObject(brushBody);
    }
};

// --------------------- Game ---------------------
class Game {
private:
    Snake snake;
    std::unique_ptr<Food> food;
    std::atomic<Dir> dir;
    std::atomic<Dir> nextDir;
    std::atomic<bool> running;
    std::thread loopThread;
    std::mutex foodMtx;
    int updateMs;
    HWND hwnd;
    std::mt19937 rng;

public:
    std::atomic<int> score{ 0 };

    Game(HWND hwnd_) : dir(Dir::Right), nextDir(Dir::Right), running(false), updateMs(BASE_SPEED_MS), hwnd(hwnd_) {
        std::random_device rd;
        rng.seed(rd());
        placeFood();
    }

    ~Game() {
        stop();
    }

    void start() {
        if (running.load()) return;
        running.store(true);
        snake.reset();
        dir.store(Dir::Right);
        nextDir.store(Dir::Right);
        updateMs = BASE_SPEED_MS;
        score.store(0);
        placeFood();
        loopThread = std::thread(&Game::gameLoop, this);
    }

    void stop() {
        if (!running.load()) return;
        running.store(false);
        if (loopThread.joinable()) loopThread.join();
    }

    void togglePause() {
        bool r = running.load();
        if (r) stop(); else start();
    }

    void setDirection(Dir d) {
        // prevent reversing directly
        Dir cur = dir.load();
        if ((int)cur % 2 == (int)d % 2) {
            // same axis -> allow if not opposite
            if (((int)cur + 2) % 4 == (int)d) {
                return; // opposite - ignore
            }
        }
        nextDir.store(d);
    }

    // generate random food position not overlapping snake
    void placeFood() {
        std::lock_guard<std::mutex> lk(foodMtx);
        std::uniform_int_distribution<int> dx(0, GRID_COLS - 1);
        std::uniform_int_distribution<int> dy(0, GRID_ROWS - 1);
        int tries = 0;
        int fx, fy;
        do {
            fx = dx(rng);
            fy = dy(rng);
            tries++;
            if (tries > 1000) break;
        } while (snake.occupies(fx, fy));
        food = GameFactory::instance().createFood(fx, fy);
    }

    void gameLoop() {
        using clock = std::chrono::steady_clock;
        auto nextTick = clock::now();
        while (running.load()) {
            nextTick += std::chrono::milliseconds(updateMs);

            // apply direction
            Dir nd = nextDir.load();
            dir.store(nd);

            // check eat & move
            bool grow = false;
            POINT headBefore = snake.head();
            // compute next head pos based on nd
            POINT nh = headBefore;
            switch (nd) {
            case Dir::Up: nh.y = Wrap(nh.y - 1, GRID_ROWS); break;
            case Dir::Right: nh.x = Wrap(nh.x + 1, GRID_COLS); break;
            case Dir::Down: nh.y = Wrap(nh.y + 1, GRID_ROWS); break;
            case Dir::Left: nh.x = Wrap(nh.x - 1, GRID_COLS); break;
            }

            {
                std::lock_guard<std::mutex> lk(foodMtx);
                if (food && food->pos.x == nh.x && food->pos.y == nh.y) {
                    grow = true;
                    score.fetch_add(1);
                }
            }

            snake.move(nd, grow);

            if (grow) {
                placeFood();
                // speed up
                updateMs -= SPEED_DECREMENT;
                if (updateMs < MAX_SPEED_MS) updateMs = MAX_SPEED_MS;
            }

            // detect collision with self
            if (snake.checkCollisionWithSelf()) {
                running.store(false);
                // show a message box on the main thread using PostMessage
                PostMessage(hwnd, WM_USER + 1, 0, 0);
                break;
            }

            // request redraw
            InvalidateRect(hwnd, nullptr, FALSE);

            std::this_thread::sleep_until(nextTick);
        }
    }

    void draw(HDC hdc) {
        // draw grid background
        RECT full{ 0, 0, GRID_COLS * CELL_SIZE, GRID_ROWS * CELL_SIZE };
        HBRUSH bg = CreateSolidBrush(RGB(10, 10, 40));
        HBRUSH old = (HBRUSH)SelectObject(hdc, bg);
        FillRect(hdc, &full, bg);
        SelectObject(hdc, old);
        DeleteObject(bg);

        // grid lines (optional subtle)
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(40, 40, 80));
        HPEN oldPen = (HPEN)SelectObject(hdc, pen);
        for (int x = 0; x <= GRID_COLS; ++x) {
            MoveToEx(hdc, x * CELL_SIZE, 0, nullptr);
            LineTo(hdc, x * CELL_SIZE, GRID_ROWS * CELL_SIZE);
        }
        for (int y = 0; y <= GRID_ROWS; ++y) {
            MoveToEx(hdc, 0, y * CELL_SIZE, nullptr);
            LineTo(hdc, GRID_COLS * CELL_SIZE, y * CELL_SIZE);
        }
        SelectObject(hdc, oldPen);
        DeleteObject(pen);

        // draw food
        {
            std::lock_guard<std::mutex> lk(foodMtx);
            if (food) food->draw(hdc);
        }

        // draw snake
        snake.draw(hdc);

        // draw score
        std::ostringstream ss;
        ss << "Score: " << score.load() << "   Speed(ms): " << updateMs;
        std::string s = ss.str();
        SetBkMode(hdc, TRANSPARENT);
        RECT textR{ 4, GRID_ROWS * CELL_SIZE + 4, GRID_COLS * CELL_SIZE, GRID_ROWS * CELL_SIZE + 28 };
        DrawTextA(hdc, s.c_str(), (int)s.size(), &textR, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
    }

    void onUserRestart() {
        // restart the game
        // ensure thread stopped, then start
        stop();
        start();
    }
};

// --------------------- Global app state ---------------------
static HWND g_hwnd = nullptr;
static std::unique_ptr<Game> g_game;

// --------------------- Win32 helpers ---------------------
void centerWindow(HWND hwnd) {
    RECT rc;
    GetWindowRect(hwnd, &rc);
    int w = rc.right - rc.left;
    int h = rc.bottom - rc.top;
    int sw = GetSystemMetrics(SM_CXSCREEN);
    int sh = GetSystemMetrics(SM_CYSCREEN);
    SetWindowPos(hwnd, nullptr, (sw - w) / 2, (sh - h) / 2, 0, 0, SWP_NOZORDER | SWP_NOSIZE);
}

// --------------------- Main ---------------------
int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE, LPSTR, int nCmdShow) {
    const char CLASS_NAME[] = "SnakeWin32Class";

    WNDCLASS wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInstance;
    wc.lpszClassName =  (LPCWSTR) CLASS_NAME;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);

    RegisterClass(&wc);

    int winW = GRID_COLS * CELL_SIZE + WINDOW_MARGIN * 2;
    int winH = GRID_ROWS * CELL_SIZE + 80; // extra for text
    g_hwnd = CreateWindowEx(
        0,
   (LPCUWSTR)      CLASS_NAME,
        L"Snake (Singleton Factory + Atomic Thread)",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, winW, winH,
        nullptr, nullptr, hInstance, nullptr
    );

    if (!g_hwnd) return 0;
    ShowWindow(g_hwnd, nCmdShow);
    centerWindow(g_hwnd);

    // create game
    g_game = std::make_unique<Game>(g_hwnd);
    g_game->start();

    // message loop
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    // cleanup
    g_game->stop();
    g_game.reset();
    return 0;
}

// --------------------- Input handling & WndProc ---------------------
void drawClient(HWND hwnd, HDC hdc) {
    // draw playable area and game
    if (g_game) {
        g_game->draw(hdc);
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {
    case WM_CREATE:
        return 0;

    case WM_SIZE:
        InvalidateRect(hwnd, nullptr, TRUE);
        return 0;

    case WM_KEYDOWN: {
        if (!g_game) break;
        switch (wParam) {
        case VK_UP:    g_game->setDirection(Dir::Up); break;
        case VK_RIGHT: g_game->setDirection(Dir::Right); break;
        case VK_DOWN:  g_game->setDirection(Dir::Down); break;
        case VK_LEFT:  g_game->setDirection(Dir::Left); break;
        case 'P': // pause / resume
        case 'p': g_game->togglePause(); break;
        case 'R': // restart
        case 'r': g_game->onUserRestart(); break;
        }
        return 0;
    }

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        // create memory DC for flicker-free drawing
        RECT client;
        GetClientRect(hwnd, &client);
        int w = client.right - client.left;
        int h = client.bottom - client.top;

        HDC memDC = CreateCompatibleDC(hdc);
        HBITMAP bmp = CreateCompatibleBitmap(hdc, w, h);
        HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, bmp);

        // fill background
        HBRUSH bg = CreateSolidBrush(RGB(30, 30, 60));
        FillRect(memDC, &client, bg);
        DeleteObject(bg);

        // draw game
        drawClient(hwnd, memDC);

        // blit
        BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);

        // cleanup
        SelectObject(memDC, oldBmp);
        DeleteObject(bmp);
        DeleteDC(memDC);

        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_USER + 1:
        // game over signalled from the game thread
    {
        int scr = g_game ? g_game->score.load() : 0;
        std::ostringstream ss;
        ss << "Game Over!\nYour score: " << scr << "\nPress R to restart.";
        MessageBoxA(hwnd, ss.str().c_str(), "Game Over", MB_OK | MB_ICONINFORMATION);
    }
    return 0;

    case WM_CLOSE:
        if (MessageBoxA(hwnd, "Quit game?", "Confirm", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            DestroyWindow(hwnd);
        }
        return 0;

    case WM_DESTROY:
        if (g_game) g_game->stop();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}






std::mutex _gamemtx; 
std::mutex  _mtx;


int _runnerGame() {

    _gamemtx.lock();
    HINSTANCE hInstance = GetModuleHandle(nullptr);
    return WinMain(hInstance, nullptr, GetCommandLineA(), SW_SHOWDEFAULT);


}
void show() {
    std::cout << "statrt" << std::endl;
}
int main()
{
    _mtx.lock();
     
    std::thread t1 (show);
    std::this_thread::sleep_for(std::chrono::milliseconds(10));

    t1.join();
    _runnerGame();




    std::cout << "Hello World!\n";
}

// Exécuter le programme : Ctrl+F5 ou menu Déboguer > Exécuter sans débogage
// Déboguer le programme : F5 ou menu Déboguer > Démarrer le débogage

// Astuces pour bien démarrer : 
//   1. Utilisez la fenêtre Explorateur de solutions pour ajouter des fichiers et les gérer.
//   2. Utilisez la fenêtre Team Explorer pour vous connecter au contrôle de code source.
//   3. Utilisez la fenêtre Sortie pour voir la sortie de la génération et d'autres messages.
//   4. Utilisez la fenêtre Liste d'erreurs pour voir les erreurs.
//   5. Accédez à Projet > Ajouter un nouvel élément pour créer des fichiers de code, ou à Projet > Ajouter un élément existant pour ajouter des fichiers de code existants au projet.
//   6. Pour rouvrir ce projet plus tard, accédez à Fichier > Ouvrir > Projet et sélectionnez le fichier .sln.

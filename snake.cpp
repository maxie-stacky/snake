/*
 * snake.cpp
 * Refactored with: better random, delta time, clean struct, no dead code
 * Compile: g++ snake.cpp -o snake -lncurses -std=c++17
 */

#include <ncurses.h>
#include <unistd.h>
#include <vector>
#include <string>
#include <chrono>
#include <random>

using namespace std;

// ─── Game Constants ─────────────────────────────────────────────
const int WIDTH = 40;
const int HEIGHT = 20;
const int TARGET_FPS = 10;
const int FRAME_MS = 1000 / TARGET_FPS;

// ─── Enums ──────────────────────────────────────────────────────
enum Direction { STOP = 0, LEFT, RIGHT, UP, DOWN };
enum GameState { MENU, PLAYING, PAUSED, GAME_OVER, QUIT };

// ─── Structs ────────────────────────────────────────────────────
struct Position {
    int x, y;
    Position(int x = 0, int y = 0) : x(x), y(y) {}
    bool operator==(const Position& other) const {
        return x == other.x && y == other.y;
    }
};

// ─── Game Class ─────────────────────────────────────────────────
class SnakeGame {
private:
    GameState state;
    Direction dir;
    Direction nextDir;
    vector<Position> snake;
    Position food;
    int score;
    int highScore;
    int moveIntervalMs;      // Milliseconds between snake moves (delta time)
    int speedLevel;          // Track how many times we've sped up
    
    // Timing
    using Clock = chrono::steady_clock;
    Clock::time_point lastMoveTime;
    
    // Random (better than rand())
    mt19937 rng;
    uniform_int_distribution<int> distX;
    uniform_int_distribution<int> distY;

public:
    SnakeGame() 
        : state(MENU), dir(STOP), nextDir(STOP),
          score(0), highScore(0), moveIntervalMs(200), speedLevel(0),
          rng(random_device{}()),
          distX(0, WIDTH - 1), distY(0, HEIGHT - 1) {}

    // ─── Initialization ─────────────────────────────────────────
    void InitNcurses() {
        initscr();
        cbreak();
        noecho();
        nodelay(stdscr, TRUE);
        keypad(stdscr, TRUE);
        curs_set(0);

        if (has_colors()) {
            start_color();
            init_pair(1, COLOR_GREEN, COLOR_BLACK);   // Snake
            init_pair(2, COLOR_RED, COLOR_BLACK);     // Food
            init_pair(3, COLOR_WHITE, COLOR_BLACK);   // Walls
            init_pair(4, COLOR_YELLOW, COLOR_BLACK);  // Score
        }
    }

    void Cleanup() {
        endwin();
    }

    void ResetGame() {
        snake.clear();
        snake.emplace_back(WIDTH / 2, HEIGHT / 2);
        dir = STOP;
        nextDir = STOP;
        score = 0;
        moveIntervalMs = 200;
        speedLevel = 0;
        lastMoveTime = Clock::now();
        SpawnFood();
        state = PLAYING;
    }

    void SpawnFood() {
        bool valid;
        do {
            valid = true;
            food = Position(distX(rng), distY(rng));
            for (const auto& segment : snake) {
                if (segment == food) {
                    valid = false;
                    break;
                }
            }
        } while (!valid);
    }

    // ─── Input Handling ────────────────────────────────────────
    void ProcessInput() {
        int ch = getch();
        if (ch == ERR) return;

        switch (state) {
            case MENU:
                if (ch == '\n' || ch == ' ') {
                    ResetGame();
                } else if (ch == 'q' || ch == 'Q') {
                    state = QUIT;
                }
                break;

            case PLAYING:
                switch (ch) {
                    case KEY_LEFT:  case 'a': case 'A':
                        if (dir != RIGHT) nextDir = LEFT;
                        break;
                    case KEY_RIGHT: case 'd': case 'D':
                        if (dir != LEFT) nextDir = RIGHT;
                        break;
                    case KEY_UP:    case 'w': case 'W':
                        if (dir != DOWN) nextDir = UP;
                        break;
                    case KEY_DOWN:  case 's': case 'S':
                        if (dir != UP) nextDir = DOWN;
                        break;
                    case 'p': case 'P':
                        state = PAUSED;
                        break;
                    case 'q': case 'Q':
                        state = GAME_OVER;
                        break;
                }
                break;

            case PAUSED:
                if (ch == 'p' || ch == 'P' || ch == ' ') {
                    state = PLAYING;
                    lastMoveTime = Clock::now();  // Reset timer so no instant jump
                } else if (ch == 'q' || ch == 'Q') {
                    state = MENU;
                }
                break;

            case GAME_OVER:
                if (ch == '\n' || ch == ' ') {
                    ResetGame();
                } else if (ch == 'q' || ch == 'Q') {
                    state = MENU;
                }
                break;
        }
    }

    // ─── Update Logic ──────────────────────────────────────────
    void Update() {
        if (state != PLAYING) return;

        // Delta time: only move when enough time has passed
        auto now = Clock::now();
        auto elapsed = chrono::duration_cast<chrono::milliseconds>(now - lastMoveTime).count();
        
        if (elapsed < moveIntervalMs) return;
        
        lastMoveTime = now;  // Reset the timer

        dir = nextDir;
        if (dir == STOP) return;

        // Calculate new head position
        Position newHead = snake[0];
        switch (dir) {
            case LEFT:  newHead.x--; break;
            case RIGHT: newHead.x++; break;
            case UP:    newHead.y--; break;
            case DOWN:  newHead.y++; break;
            default: return;
        }

        // Wall collision
        if (newHead.x < 0 || newHead.x >= WIDTH || 
            newHead.y < 0 || newHead.y >= HEIGHT) {
            GameOver();
            return;
        }

        // Self collision
        for (const auto& segment : snake) {
            if (segment == newHead) {
                GameOver();
                return;
            }
        }

        // Move snake
        snake.insert(snake.begin(), newHead);

        // Check food
        if (newHead == food) {
            score += 10;
            if (score > highScore) highScore = score;
            
            // Speed up every 50 points, cap at 50ms
            if (score % 50 == 0 && moveIntervalMs > 50) {
                moveIntervalMs -= 20;
                speedLevel++;
            }
            
            SpawnFood();
        } else {
            snake.pop_back();
        }
    }

    void GameOver() {
        state = GAME_OVER;
        if (score > highScore) highScore = score;
    }

    // ─── Rendering ─────────────────────────────────────────────
    void Render() {
        clear();

        switch (state) {
            case MENU:      RenderMenu(); break;
            case PLAYING:   RenderGame(); break;
            case PAUSED:    RenderPause(); break;
            case GAME_OVER: RenderGameOver(); break;
            case QUIT:      break;
        }

        refresh();
    }

    void RenderMenu() {
        int centerY = HEIGHT / 2 - 3;
        int centerX = WIDTH / 2 - 10;

        mvprintw(centerY, centerX,     "╔══════════════════════╗");
        mvprintw(centerY + 1, centerX, "║     SNAKE GAME       ║");
        mvprintw(centerY + 2, centerX, "╠══════════════════════╣");
        mvprintw(centerY + 3, centerX, "║  ENTER/SPACE to Play ║");
        mvprintw(centerY + 4, centerX, "║  Q to Quit           ║");
        mvprintw(centerY + 5, centerX, "╚══════════════════════╝");

        if (highScore > 0) {
            mvprintw(centerY + 7, centerX + 3, "High Score: %d", highScore);
        }
    }

    void RenderGame() {
        // Draw border
        if (has_colors()) attron(COLOR_PAIR(3));
        for (int x = 0; x < WIDTH + 2; x++) {
            mvaddch(0, x, '-');
            mvaddch(HEIGHT + 1, x, '-');
        }
        for (int y = 0; y < HEIGHT + 2; y++) {
            mvaddch(y, 0, '|');
            mvaddch(y, WIDTH + 1, '|');
        }
        if (has_colors()) attroff(COLOR_PAIR(3));

        // Draw snake
        if (has_colors()) attron(COLOR_PAIR(1));
        for (size_t i = 0; i < snake.size(); i++) {
            char c = (i == 0) ? 'O' : 'o';
            mvaddch(snake[i].y + 1, snake[i].x + 1, c);
        }
        if (has_colors()) attroff(COLOR_PAIR(1));

        // Draw food
        if (has_colors()) attron(COLOR_PAIR(2));
        mvaddch(food.y + 1, food.x + 1, '#');
        if (has_colors()) attroff(COLOR_PAIR(2));

        // Draw UI
        if (has_colors()) attron(COLOR_PAIR(4));
        mvprintw(HEIGHT + 3, 0, "Score: %d  |  High: %d  |  Speed: %d  |  P: Pause  |  Q: Quit", 
                 score, highScore, speedLevel);
        if (has_colors()) attroff(COLOR_PAIR(4));
    }

    void RenderPause() {
        RenderGame();
        int centerY = HEIGHT / 2;
        int centerX = WIDTH / 2 - 5;
        mvprintw(centerY, centerX, "[ PAUSED ]");
        mvprintw(centerY + 1, centerX - 3, "P to resume");
    }

    void RenderGameOver() {
        RenderGame();
        int centerY = HEIGHT / 2;
        int centerX = WIDTH / 2 - 8;

        mvprintw(centerY, centerX,     "╔══════════════════╗");
        mvprintw(centerY + 1, centerX, "║   GAME OVER!     ║");
        mvprintw(centerY + 2, centerX, "║   Score: %3d     ║", score);
        mvprintw(centerY + 3, centerX, "╠══════════════════╣");
        mvprintw(centerY + 4, centerX, "║ ENTER: Restart   ║");
        mvprintw(centerY + 5, centerX, "║ Q: Main Menu     ║");
        mvprintw(centerY + 6, centerX, "╚══════════════════╝");
    }

    // ─── Main Loop ─────────────────────────────────────────────
    void Run() {
        InitNcurses();

        while (state != QUIT) {
            auto frameStart = chrono::steady_clock::now();

            ProcessInput();
            Update();
            Render();

            // Frame rate limiting
            auto frameEnd = chrono::steady_clock::now();
            auto elapsed = chrono::duration_cast<chrono::milliseconds>(frameEnd - frameStart).count();
            if (elapsed < FRAME_MS) {
                usleep((FRAME_MS - elapsed) * 1000);
            }
        }

        Cleanup();
    }
};

// ─── Entry Point ────────────────────────────────────────────────
int main() {
    SnakeGame game;
    game.Run();
    return 0;
}
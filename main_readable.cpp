#include "raylib.h"
#include <iostream>
#include <string>
#include <vector>
#include <filesystem>
#include <algorithm>
#include <SFML/Network.hpp>
#include <cstdint>

using namespace std;

// Shared game state and rendering settings.
Color highlightColor = Fade(BLACK, 0.3f);

sf::TcpSocket sock;

Texture2D textures[5] = {};
vector<char> boatIndexes;

int TURN = 0;
int boatQuantities[5] = {3, 3, 2, 1, 1};

// Count the cells occupied by the full fleet.
int CalculateTargetCells() {
    int counter = 0;
    for (int i = 0; i < 5; i++) {
        counter += boatQuantities[i] * (i + 1);
    }
    return counter;
}

const int target = CalculateTargetCells();
bool debug = false;

bool once = true;
bool locked = false;
bool selectedPos = false;
bool menu = true;
bool arrange = false;
bool host = false;
bool join = false;
bool battle = false;
bool ready = false;
bool opponentReady = false;
bool gotEnemyGrid = false;
bool yourTurn = false;
bool sunk = false;
bool searching = false;
bool listening = false;

double lastBeacon = -1;
int counter = 0;

bool won = false;
bool lost = false;

bool disconnected = false;

constexpr int targetFps = 60;

constexpr float screenWidth = 1600 * 0.8;  //x
constexpr float screenHeight = 1000 * 0.8; //y

const char *debug_messages[20];

float minDimension = min(screenWidth, screenHeight);
float cw = minDimension / 12;
float gsy = cw, gsx = abs(screenWidth - screenHeight) / 2 - 2 * cw;

// Integer grid coordinates. (-1, -1) represents an unset position.
class vector2 {
  public:
    int x = -1, y = -1;

    vector2(int x = -1, int y = -1) : x(x), y(y) {}
    bool operator==(const vector2 &other) const { return x == other.x && y == other.y; }

    bool operator!=(const vector2 &other) const { return !(*this == other); }
};

// Each entry stores the start and end cells of one sunk ship.
vector2 sunkLines[10][2];

// A board stores ship positions separately from shot and hover markers.
class Grid {
    float side;

  public:
    float startX, startY, cellSide;
    char grid[10][10];
    char strikeGrid[10][10]{};
    Grid(float startX, float startY, float side) {
        this->startX = startX;
        this->startY = startY;
        this->side = side;
        cellSide = side / 10;
        for (int i = 0; i < 10; i++) {
            for (int j = 0; j < 10; j++) {
                grid[i][j] = '.';
                strikeGrid[i][j] = '.';
            }
        }
    }
    void setSide(float newSide) {
        side = newSide;
        cellSide = side / 10;
    }
    void Draw() {
        for (int i = 0; i <= 10; i++) {
            DrawLine(startX, startY + cellSide * i, startX + cellSide * 10, startY + cellSide * i, BLACK);
            DrawLine(startX + cellSide * i, startY, startX + cellSide * i, startY + cellSide * 10, BLACK);
        }
        for (int i = 0; i < 10; i++) {
            for (int j = 0; j < 10; j++) {
                float cx = startX + cellSide * i;
                float cy = startY + cellSide * j;
                if (grid[i][j] == 'h') {
                    DrawRectangle(cx, cy, round(cellSide), round(cellSide), highlightColor);
                }
                DrawText(TextFormat("%c", grid[i][j]), cx + 4, cy + 4, 14, BLACK);
                
            }
        }
    }
    void DrawStrikes() {
        float pad = cellSide * 0.2f;
        float thick = max(2.0f, cellSide * 0.1f);
        float r = cellSide * 5 / 8 - pad;

        for (int i = 0; i < 10; i++) {
            for (int j = 0; j < 10; j++) {
                float cx = startX + cellSide * i;
                float cy = startY + cellSide * j;

                if (strikeGrid[i][j] == 'x') {
                    DrawLineEx({cx + pad, cy + pad}, {cx + cellSide - pad, cy + cellSide - pad}, thick, RED);
                    DrawLineEx({cx + cellSide - pad, cy + pad}, {cx + pad, cy + cellSide - pad}, thick, RED);
                }
                if (strikeGrid[i][j] == 'o') {
                    Vector2 center = {cx + cellSide / 2, cy + cellSide / 2};
                    DrawRing(center, r - thick, r, 0, 360, 64, DARKBLUE);
                }
            }
        }
    }
    void DrawSunkLines() {
        float thick = max(2.0f, cellSide * 0.1f);
        for (int i = 0; i < 10; i++) {
            if (sunkLines[i][0] != vector2(-1, -1) && sunkLines[i][1] != vector2(-1, -1)) {
                float x1 = startX + cellSide * (sunkLines[i][0].x + 0.2f);
                float y1 = startY + cellSide * (sunkLines[i][0].y + 0.5f);

                float x2 = startX + cellSide * (sunkLines[i][1].x + 0.8f);
                float y2 = startY + cellSide * (sunkLines[i][1].y + 0.5f);

                DrawLineEx({x1, y1}, {x2, y2}, thick, GREEN);
            }
        }
    }
    void HighlightMouse() {
        for (int i = 0; i < 10; i++) {
            for (int j = 0; j < 10; j++) {
                float cx = startX + cellSide * i;
                float cy = startY + cellSide * j;
                if (strikeGrid[i][j] == 'm') {
                    DrawRectangle(startX, cy, round(cellSide * 10), round(cellSide), highlightColor);
                    DrawRectangle(cx, startY, round(cellSide), round(cellSide * 10), highlightColor);
                    DrawRectangle(cx, cy, round(cellSide), round(cellSide), RED);
                }
            }
        }
    }
    void DrawCoordinates() {
        for (int i = 0; i < 10; i++) {
            float cx = startX + cellSide * i;
            float cy = startY + cellSide * i;
            DrawText(TextFormat("%c", char(65 + i)), startX - cellSide, cy, cellSide, BLACK);
            DrawText(TextFormat("%d", i + 1), cx + 10, startY - cellSide, cellSide, BLACK);
        }
    }
    void DrawLoop(
        const vector<void (*)(int, int)>
            &functions) {
        for (int i = 0; i < 10; i++) {
            for (int j = 0; j < 10; j++) {
                for (int k = 0; k < functions.size(); k++) {
                    functions[k](i, j);
                }
            }
        }
    }
};

Grid myGrid = {gsx, gsy, cw * 10};
Grid selectorGrid = {gsx, gsy, cw * 10};

bool PosOnGrid(int x, int y) {
    if (x >= myGrid.startX && x <= myGrid.startX + myGrid.cellSide * 10 && y >= myGrid.startY &&
        y <= myGrid.startY + myGrid.cellSide * 10) {
        return true;
    }
    return false;
}

// A ship can be dragged, rotated and snapped to the player board.
class Ship {
    float shipPad = 4.0f; // margine in pixel dai bordi della cella
  public:
    float x = 0, y = 0;
    int w, h; // w and h are mesured in cellSide
    const int tag;
    bool dragging = false, horizontal = true;
    float dx = 0, dy = 0;
    Texture2D tex;
    Ship(float x, float y, int w, int h, const int tag, Texture2D tex) : tag(tag) {
        this->x = x;
        this->y = y;
        this->w = w;
        this->h = h;
        this->tex = tex;
    }

    float restx = x, resty = y;
    vector2 selectedGridPos = {-1, -1};
    bool restHorizontal = true;
    bool hasSnapPos() {
        for (int i = 0; i < 10; i++) {
            for (int j = 0; j < 10; j++) {
                if (myGrid.grid[i][j] == 'h') {
                    return true;
                }
            }
        }
        return false;
    }
    bool isMouseOn() {
        float mx = GetMouseX();
        float my = GetMouseY();
        if (mx > x && mx < x + w * myGrid.cellSide && my > y && my < y + h * myGrid.cellSide) {
            return true;
        }
        return false;
    }
    bool isOnGrid() {
        if (x > myGrid.startX - w * myGrid.cellSide * 3 / 4 && x < myGrid.startX + myGrid.cellSide * 10 &&
            y > myGrid.startY - h * myGrid.cellSide * 3 / 4 && y < myGrid.startY + myGrid.cellSide * 10) {
            return true;
        }
        return false;
    }
    Rectangle rec() { return Rectangle{x, y, w * myGrid.cellSide, h * myGrid.cellSide}; }
    void Rotate90() {
        std::swap(w, h);
        horizontal = !horizontal;
    }
    vector2 selectGamePosition() {
        int selectedX, selectedY;

        if (x < myGrid.startX - w * myGrid.cellSide * 3 / 4 && x < myGrid.startX + myGrid.cellSide * 10) {
            selectedX = 0;
        }
        if (y < myGrid.startY - h * myGrid.cellSide * 3 / 4 && y < myGrid.startY + myGrid.cellSide * 10) {
            selectedY = 0;
        }
        for (int i = 1; i <= 10; i++) {
            if (x < myGrid.startX + myGrid.cellSide * i) {
                if (x - (myGrid.startX + myGrid.cellSide * (i - 1)) <= myGrid.cellSide / 2) {
                    selectedX = i - 1;
                } else {
                    if (i != 10) {
                        selectedX = i;
                    } else {
                        selectedX = i - 1;
                    }
                }
                break;
            }
        }
        for (int i = 1; i <= 10; i++) {
            if (y < myGrid.startY + myGrid.cellSide * i) {
                if (y - (myGrid.startY + myGrid.cellSide * (i - 1)) <= myGrid.cellSide / 2) {
                    selectedY = i - 1;
                } else {
                    if (i != 10) {
                        selectedY = i;
                    } else {
                        selectedY = i - 1;
                    }
                }
                break;
            }
        }
        return vector2(selectedX, selectedY);
    }
    // Restore the previous position if placement is invalid, or commit the preview cells.
    void Snap() {
        bool found = false;
        dragging = false;
        if (!isOnGrid() || !hasSnapPos()) {
            x = restx;
            y = resty;
            if (restHorizontal != horizontal) {
                Rotate90();
            }
            if (PosOnGrid(restx, resty)) {
                vector2 gridPos = selectGamePosition();
                if (horizontal) {
                    for (int i = 0; i < w * h; i++) {
                        myGrid.grid[gridPos.x + i][gridPos.y] = '0' + tag;
                    }
                } else {
                    for (int i = 0; i < w * h; i++) {
                        myGrid.grid[gridPos.x][gridPos.y + i] = '0' + tag;
                    }
                }
            }
        }
        else {
            for (int i = 0; i < 10; i++) {
                for (int j = 0; j < 10; j++) {
                    if (myGrid.grid[i][j] == 'h') {
                        selectedGridPos = {i, j};
                        x = myGrid.startX + myGrid.cellSide * i;
                        y = myGrid.startY + myGrid.cellSide * j;
                        found = true;
                        break;
                    }
                }
                if (found)
                    break;
            }
            for (int i = 0; i < 10; i++) {
                for (int j = 0; j < 10; j++) {
                    if (myGrid.grid[i][j] == 'h') {
                        myGrid.grid[i][j] = '0' + tag;
                    }
                }
            }
        }
    }
    // Update the dragged ship and mark the cells where it could be placed.
    void Movable() {
        if (isMouseOn() && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            dragging = true;
            dx = GetMouseX() - x;
            dy = GetMouseY() - y;
            restx = x, resty = y;
            restHorizontal = horizontal;
        }
        if (dragging) {
            if (IsKeyPressed(KEY_R)) {
                Rotate90();
            }
            x = GetMouseX() - dx;
            y = GetMouseY() - dy;

            for (int i = 0; i < 10; i++) {
                for (int j = 0; j < 10; j++) {
                    if (myGrid.grid[i][j] == 'h' || myGrid.grid[i][j] == '0' + tag) {
                        myGrid.grid[i][j] = '.';
                    }
                }
            }
            if (isOnGrid()) {
                vector2 gridPos = selectGamePosition();

                debug_messages[0] = TextFormat("Pos: %d:%d", gridPos.x, gridPos.y);
                if (horizontal) {
                    int blockPosR = gridPos.x; //Position of the first block to the right
                    while (blockPosR < 10) {
                        if (myGrid.grid[blockPosR][gridPos.y] != '.') {
                            break;
                        }
                        blockPosR++;
                    }
                    debug_messages[2] = TextFormat("%d", blockPosR);
                    int remainR = blockPosR - gridPos.x;
                    debug_messages[1] = TextFormat("%d", remainR);
                    if (remainR >= w * h) {
                        for (int i = 0; i < w * h; i++) {
                            myGrid.grid[gridPos.x + i][gridPos.y] = 'h';
                        }

                    } else {
                        int remainL = 0; // distance until the first block to the left
                        for (int i = gridPos.x; i >= 0; i--) {
                            if (myGrid.grid[i][gridPos.y] != '.') {
                                break;
                            }
                            remainL++;
                        }
                        debug_messages[3] = TextFormat("%d", remainL);
                        if (remainL + remainR - 1 >= w * h) {
                            for (int i = 1; i <= w * h; i++) {
                                myGrid.grid[blockPosR - i][gridPos.y] = 'h';
                            }
                        }
                    }
                } else {
                    int blockPosD = gridPos.y; //Position of the first block to the Down
                    while (blockPosD < 10) {
                        if (myGrid.grid[gridPos.x][blockPosD] != '.') {
                            break;
                        }
                        blockPosD++;
                    }
                    int remainD = blockPosD - gridPos.y;
                    if (remainD >= w * h) {
                        for (int i = 0; i < w * h; i++) {
                            myGrid.grid[gridPos.x][gridPos.y + i] = 'h';
                        }

                    } else {
                        int remainU = 0; // distance until the first block up
                        for (int i = gridPos.y; i >= 0; i--) {
                            if (myGrid.grid[gridPos.x][i] != '.') {
                                break;
                            }
                            remainU++;
                        }
                        debug_messages[3] = TextFormat("%d", remainU);
                        if (remainU + remainD - 1 >= w * h) {
                            for (int i = 1; i <= w * h; i++) {
                                myGrid.grid[gridPos.x][blockPosD - i] = 'h';
                            }
                        }
                    }
                }
            }
            if (IsMouseButtonReleased(MOUSE_LEFT_BUTTON)) {
                Snap();
            }
        }
    }
    void Draw() {
        int len = horizontal ? w : h;
        float L = len * myGrid.cellSide - 2 * shipPad;
        float H = myGrid.cellSide - 2 * shipPad;
        Rectangle src = {0, 0, (float)tex.width, (float)tex.height};
        Rectangle dest = {x + w * myGrid.cellSide / 2, y + h * myGrid.cellSide / 2, L, H};
        Vector2 origin = {L / 2, H / 2};
        DrawTexturePro(tex, src, dest, origin, horizontal ? 0.0f : 90.0f, WHITE);
    }
    void DrawOnGrid() {
        int len = horizontal ? w : h;
        float L = len * myGrid.cellSide - 2 * shipPad;
        float H = myGrid.cellSide - 2 * shipPad;
        float cx = myGrid.startX + myGrid.cellSide * selectedGridPos.x;
        float cy = myGrid.startY + myGrid.cellSide * selectedGridPos.y;
        Rectangle src = {0, 0, (float)tex.width, (float)tex.height};
        Rectangle dest = {cx + w * myGrid.cellSide / 2, cy + h * myGrid.cellSide / 2, L, H};
        Vector2 origin = {L / 2, H / 2};
        DrawTexturePro(tex, src, dest, origin, horizontal ? 0.0f : 90.0f, WHITE);
    }
};
// Frame-based timer for temporary screen effects.
struct Effect {
    int duration;
    int elapsed;
    bool active;
    bool once = false;
};
// A clickable text button with an active and inactive appearance.
class TextButton {
  public:
    bool active = true;
    float x, y;
    int fontSize;
    const char *label;
    Rectangle bounds;
    Color color = LIGHTGRAY;
    TextButton(float x, float y, int font, const char *label) {
        this->x = x;
        this->y = y;
        this->fontSize = font;
        this->label = label;
        bounds = {x, y, (float)MeasureText(label, font) + 20, (float)font + 20};
    }
    bool IsClicked() const {
        return active && CheckCollisionPointRec(GetMousePosition(), bounds) &&
               IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
    }
    void Draw() const {
        DrawRectangleRec(bounds, color);
        DrawText(label, bounds.x + 10, bounds.y + 10, fontSize,
                 CheckCollisionPointRec(GetMousePosition(), bounds) && active ? BLUE : BLACK);
    }
    void Activate() {
        active = true;
        color = LIGHTGRAY;
    }
    void Deactivate() {
        active = false;
        color = Fade(BLACK, 0.4f);
    }
};

vector<Ship> boats;

void InitGrid(Grid &grid) {
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            grid.grid[i][j] = '.';
        }
    }
}
void Debug() {
    int count = 0;
    for (const char *message : debug_messages) {
        DrawText(message, screenWidth - MeasureText(message, 10) - 20, 40 + 10 * count, 10, BLACK);
        count++;
    }
}
// Load one texture for each ship size after the window is initialized.
void InitTextures() {
    for (int i = 0; i < 5; i++) {
        std::string path = "resources/Ship" + std::to_string(i + 1) + ".png";
        Texture2D tex = LoadTexture(path.c_str());
        GenTextureMipmaps(&tex);
        SetTextureFilter(tex, TEXTURE_FILTER_TRILINEAR);
        textures[i] = tex;
    }
}
void TimerStart(Effect *t, int duration) {
    t->duration = duration;
    t->elapsed = 0;
    t->active = true;
}
bool TimerUpdate(Effect *t) {
    if (!t->active)
        return false;
    if (++t->elapsed >= t->duration)
        t->active = false;
    return t->active;
}
bool IsIn(char x, vector<char> &y) {
    for (int i = 0; i < y.size(); i++) {
        if (y[i] == x)
            return true;
    }
    return false;
}
// Verify that every ship tag appears on the placement board.
bool CheckGrid(Grid grid) {
    vector<char> seen;
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            if (grid.grid[i][j] != '.') {
                if (!IsIn(grid.grid[i][j], seen)) {
                    seen.push_back(grid.grid[i][j]);
                }
            }
        }
    }
    sort(seen.begin(), seen.end());
    return seen == boatIndexes;
}
// Move the temporary hover marker to the cell under the mouse.
void FollowMouse(Grid &grid) {
    int mx = GetMouseX();
    int my = GetMouseY();
    vector2 pos = {-1, -1};
    for (int i = 0; i < 11; i++) {
        if (mx < grid.startX + grid.cellSide * i) {
            pos.x = i - 1;
            break;
        }
    }
    for (int i = 0; i < 11; i++) {
        if (my < grid.startY + grid.cellSide * i) {
            pos.y = i - 1;
            break;
        }
    }
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            if (grid.strikeGrid[i][j] == 'm') {
                grid.strikeGrid[i][j] = '.';
            }
        }
    }
    if (pos.x >= 0 && pos.y >= 0 && grid.strikeGrid[pos.x][pos.y] == '.')
        grid.strikeGrid[pos.x][pos.y] = 'm';
}
bool CheckStrike(vector2 sPos, Grid &grid) { return grid.grid[sPos.x][sPos.y] != '.'; }
// The game ends when every occupied cell has been hit.
bool CheckWin(char controlGrid[10][10], char strikeGrid[10][10]) {
    int count = 0;
    for (int i = 0; i < 10; i++) {
        for (int j = 0; j < 10; j++) {
            if (controlGrid[i][j] != '.') {
                if (strikeGrid[i][j] == 'x') {
                    count++;
                }
            }
        }
    }
    return target == count;
}
// Check whether every cell of the struck ship has been hit.
bool CheckFallen(vector2 sPos, Grid &grid) {
    if (CheckStrike(sPos, grid)) {
        char tag = grid.grid[sPos.x][sPos.y];
        int countS = 0;
        for (int i = 0; i < 10; i++) {
            if (grid.grid[i][sPos.y] == tag && grid.strikeGrid[i][sPos.y] == 'x') {
                countS++;
            }
            if (grid.grid[sPos.x][i] == tag && grid.strikeGrid[sPos.x][i] == 'x') {
                countS++;
            }
        }
        return boats.at(tag - '0').w * boats.at(tag - '0').h == countS - 1;
    }
    return false;
}

vector2 yourStrikePos = {-1, -1};

// Choose whether to host a game or join one.
void StartingMenu(TextButton &startButton, TextButton &hostButton) {
    startButton.Draw();
    hostButton.Draw();
    if (startButton.IsClicked()) {
        join = true;
        menu = false;
    }
    if (hostButton.IsClicked()) {
        host = true;
        menu = false;
    }
}

constexpr unsigned short TCP_PORT = 53000;
constexpr unsigned short DISCOVERY_PORT = 53001;

sf::TcpListener listener;
sf::UdpSocket udpOut;

// Listen for a player and periodically announce the host on the local network.
void HostMenu() {
    int dots = (counter / (targetFps / 3)) % 3 + 1;
    string msg = "Waiting for other player" + string(dots, '.');
    DrawText(msg.c_str(), screenWidth / 2 - MeasureText("Waiting for other player...", 90) / 2,
             screenHeight / 2, 90, BLACK);
    counter = (counter + 1) % targetFps;

    if (!listening) {
        if (listener.listen(TCP_PORT) == sf::Socket::Status::Done) {
            listener.setBlocking(false);
            udpOut.setBlocking(false);
            lastBeacon = -1;
            listening = true;
        }
    } else {
        if (GetTime() - lastBeacon >= 1.0) {
            lastBeacon = GetTime();
            sf::Packet p;
            p << "BN_HOST" << (std::uint16_t)TCP_PORT;
            (void)udpOut.send(
                p, sf::IpAddress::Broadcast,
                DISCOVERY_PORT);
        }
        if (listener.accept(sock) ==
            sf::Socket::Status::
                Done) {
            sock.setBlocking(false);
            listener.close();
            listening = false;
            yourTurn = true;
            host = false;
            arrange = true;
        }
    }
}

sf::UdpSocket udpIn;

// Listen for a host announcement, then connect to its TCP socket.
void JoinMenu() {
    int dots = (counter / (targetFps / 3)) % 3 + 1;
    string msg = "Searching for a game" + string(dots, '.');
    DrawText(msg.c_str(), screenWidth / 2 - MeasureText("Searching for a game...", 90) / 2, screenHeight / 2,
             90, BLACK);
    counter = (counter + 1) % targetFps;

    if (!searching) {
        if (udpIn.bind(DISCOVERY_PORT) == sf::Socket::Status::Done) {
            udpIn.setBlocking(false);
            searching = true;
        }
        return;
    }

    sf::Packet in;
    std::optional<sf::IpAddress> from;
    unsigned short fromPort;

    if (udpIn.receive(in, from, fromPort) ==
        sf::Socket::Status::
            Done) {
        std::string tag;
        std::uint16_t port;
        if ((in >> tag >> port) && tag == "BN_HOST" && port >= 1024 &&
            from) {
            if (sock.connect(*from, port, sf::seconds(3)) ==
                sf::Socket::Status::Done) {
                sock.setBlocking(
                    false);
                udpIn.unbind();
                searching = false;
                join = false;
                arrange = true;
            }
        }
    }
}
// Process all currently available game messages without waiting for another packet.
void PollNetwork() {
    while (true) {
        sf::Packet in;
        sf::Packet out;
        sf::Socket::Status st = sock.receive(in);

        if (st == sf::Socket::Status::NotReady)
            break; // nothing left this frame
        if (st == sf::Socket::Status::Disconnected) {
            // go back to the menu
            disconnected = true;
            break;
        }
        if (st != sf::Socket::Status::Done)
            break;

        std::string cmd;
        if (!(in >> cmd))
            continue; // malformed packet

        // Each command has its own payload after the command name.
        if (cmd == "READY") {
            opponentReady = true;
        } else if (cmd == "UNREADY") {
            opponentReady = false;
        } else if (cmd == "STRIKE") {
            yourTurn = true;
            vector2 receivedStrike{-1, -1};
            in >> receivedStrike.x;
            in >> receivedStrike.y;
            if (receivedStrike.x != -1 && receivedStrike.y != -1) {
                myGrid.strikeGrid[receivedStrike.x][receivedStrike.y] =
                    CheckStrike(receivedStrike, myGrid) ? 'x' : 'o';
                if (CheckStrike(receivedStrike, myGrid))
                    out << "HIT";
                else
                    out << "MISS";
                out << receivedStrike.x << receivedStrike.y;
                (void)sock.send(out);
                if (CheckFallen(receivedStrike, myGrid)) {
                    out.clear();
                    if (CheckWin(myGrid.grid, myGrid.strikeGrid)) {
                        lost = true;

                        out << "WON";
                        (void)sock.send(out);
                        return;
                    }
                    out << "SUNK";
                    int tag = myGrid.grid[receivedStrike.x][receivedStrike.y] - '0';
                    vector2 start = boats.at(tag).selectedGridPos;
                    vector2 end = boats.at(tag).horizontal
                                      ? vector2{boats.at(tag).selectedGridPos.x + boats.at(tag).w - 1,
                                                boats.at(tag).selectedGridPos.y}
                                      : vector2{boats.at(tag).selectedGridPos.x,
                                                boats.at(tag).selectedGridPos.y + boats.at(tag).h - 1};
                    out << start.x << start.y << end.x << end.y;
                    (void)sock.send(out);
                }
            }
        } else if (cmd == "HIT") {
            int x, y;
            in >> x >> y;
            selectorGrid.strikeGrid[x][y] = 'x';
        } else if (cmd == "SUNK") {
            vector2 start{-1, -1};
            vector2 end = {-1, -1};
            in >> start.x >> start.y;
            in >> end.x >> end.y;
            for (auto &sunkLine : sunkLines) {
                if (sunkLine[0] == vector2{-1, -1}) {
                    sunkLine[0] = start;
                    sunkLine[1] = end;
                    break;
                }
            }
            sunk = true;
        } else if (cmd == "MISS") {
            int x, y;
            in >> x >> y;
            selectorGrid.strikeGrid[x][y] = 'o';
        } else if (cmd == "WON") {
            won = true;
        }
    }
}
// Place the fleet automatically for quick testing.
void AutoArrange() {
    InitGrid(myGrid);
    for (Ship &b : boats) {
        if (!b.horizontal)
            b.Rotate90();

        int gx = 0;
        int gy = b.tag;

        b.selectedGridPos = {gx, gy};
        b.x = b.restx = myGrid.startX + myGrid.cellSide * gx;
        b.y = b.resty = myGrid.startY + myGrid.cellSide * gy;
        b.restHorizontal = true;
        b.dragging = false;

        for (int i = 0; i < b.w * b.h; i++) {
            myGrid.grid[gx + i][gy] = '0' + b.tag;
        }
    }
}
// Handle ship placement and exchange readiness with the other player.
void BoatArrangement(TextButton &readyButton, Effect &redScreen) {
    if (!locked) {
        if (IsKeyPressed(KEY_A))
            AutoArrange(); // debug
        for (int i = 0; i < boats.size(); i++) {
            boats.at(i).Movable();
        }
    }
    if (!opponentReady) {
        int dots = (counter / (targetFps / 3)) % 3 + 1;
        string msg = "Waiting for opponent to ready" + string(dots, '.');
        counter = (counter + 1) % targetFps;
        DrawText(msg.c_str(), screenWidth - MeasureText("Waiting for opponent to ready...", 20) - 40,
                 readyButton.bounds.y - 20 - myGrid.cellSide, 20, BLACK);
    } else {
        DrawText("Opponent ready", screenWidth - MeasureText("Opponent ready", 20) - 40,
                 readyButton.bounds.y - 20 - myGrid.cellSide, 20, BLACK);
        if (ready) {
            string s;
            for (int j = 0; j < 10; j++)
                for (int i = 0; i < 10; i++)
                    s += myGrid.grid[i][j];
            sf::Packet pG;
            pG << "GRID" << s;
            sock.send(pG);
            battle = true;
            arrange = false;
        }
    }
    if (readyButton.IsClicked()) {
        if (CheckGrid(myGrid) && !ColorIsEqual(readyButton.color, GREEN)) {
            readyButton.color = GREEN;
            locked = true;
            sf::Packet p;
            p << "READY";
            sock.send(p);
            ready = true;
            if (opponentReady) {
                string s;
                for (int j = 0; j < 10; j++)
                    for (int i = 0; i < 10; i++)
                        s += myGrid.grid[i][j];
                sf::Packet pG;
                pG << "GRID" << s;
                sock.send(pG);
                battle = true;
                arrange = false;
            }
        } else if (ColorIsEqual(readyButton.color, GREEN)) {
            readyButton.color = LIGHTGRAY;
            locked = false;
            ready = false;
            sf::Packet p;
            p << "UNREADY";
            sock.send(p);
        } else {
            TimerStart(&redScreen, targetFps * 1);
        }
    }
    myGrid.Draw();
    myGrid.DrawCoordinates();

    readyButton.Draw();

    int draggingTag = -1;
    for (int i = 0; i < boats.size(); i++) {
        if (!boats.at(i).dragging) {
            boats.at(i).Draw();
        } else {
            draggingTag = i;
        }
    }
    if (draggingTag != -1)
        boats[draggingTag].Draw();

    if (TimerUpdate(&redScreen)) {
        float alpha = 1.0f - (float)redScreen.elapsed / redScreen.duration;
        DrawRectangle(0, 0, screenWidth, screenHeight, Fade(RED, alpha));
        DrawText("PUT ALL THE BOATS", screenWidth / 2 - MeasureText("PUT ALL THE BOATS", 80) / 2,
                 screenHeight / 2 - 40, 80, BLACK);
    }
}

// Handle turn selection, draw both boards and display battle effects.
void Battle(TextButton &sendButton, TextButton &unselectButton, Effect &redScreen, Effect &greenScreen) {
    if (once) {
        InitGrid(selectorGrid);
        myGrid.startX = selectorGrid.startX + selectorGrid.cellSide * 10 + selectorGrid.cellSide;
        myGrid.startY = selectorGrid.startY;
        myGrid.setSide(screenWidth - myGrid.startX - 10);
        once = false;
    }
    if (won) {
        sendButton.Deactivate();
        unselectButton.Deactivate();
    } else if (sunk) {
        TimerStart(&greenScreen, targetFps * 1);
        sunk = false;
    }
    if (!(won || lost)) {
        if (yourTurn) {

            DrawText("Your Turn", screenWidth - MeasureText("Your Turn", 20) - 40,
                     sendButton.bounds.y - 20 - myGrid.cellSide, 20, BLACK);
            sendButton.Activate();
            unselectButton.Activate();

            selectorGrid.HighlightMouse();
            if (!selectedPos) {
                FollowMouse(selectorGrid);
            }
            if (IsMouseButtonDown(MOUSE_LEFT_BUTTON)) {
                for (int i = 0; i < 10; i++) {
                    for (int j = 0; j < 10; j++) {
                        if (selectorGrid.strikeGrid[i][j] == 'm') {

                            yourStrikePos = {i, j};
                            selectedPos = true;
                        }
                    }
                }
            }
            if (unselectButton.IsClicked()) {
                selectedPos = false;
            }
            if ((sendButton.IsClicked() || IsKeyPressed(KEY_ENTER)) && selectedPos) {
                sf::Packet p;
                p << "STRIKE" << yourStrikePos.x << yourStrikePos.y;
                (void)sock.send(p);
                selectedPos = false;
                yourTurn = false;
            }
        } else {
            DrawText("Opponent's turn.", screenWidth - MeasureText("Opponent's turn.", 20) - 40,
                     sendButton.bounds.y - 20 - myGrid.cellSide, 20, BLACK);
            sendButton.Deactivate();
            unselectButton.Deactivate();
        }
    } else {
        if (lost) {
            if (redScreen.once) {
                TimerStart(&redScreen, targetFps * 1);
                redScreen.once = false;
            }
        }
        if (won) {
            if (greenScreen.once) {
                TimerStart(&greenScreen, targetFps * 1);
                greenScreen.once = false;
            }
        }
    }
    sendButton.Draw();
    unselectButton.Draw();
    selectorGrid.Draw();
    selectorGrid.DrawCoordinates();
    myGrid.Draw();
    myGrid.DrawCoordinates();
    for (int i = 0; i < boats.size(); i++) {
        boats.at(i).DrawOnGrid();
    }
    myGrid.DrawStrikes();
    selectorGrid.DrawStrikes();
    selectorGrid.DrawSunkLines();
    if (TimerUpdate(&redScreen)) {
        float alpha = 1.0f - (float)redScreen.elapsed / redScreen.duration;
        DrawRectangle(0, 0, screenWidth, screenHeight, Fade(RED, alpha));
    }
    if (TimerUpdate(&greenScreen)) {
        float alpha = 1.0f - (float)greenScreen.elapsed / greenScreen.duration;
        DrawRectangle(0, 0, screenWidth, screenHeight, Fade(GREEN, alpha));
        if (!won) {
            DrawText("HIT AND SUNK", screenWidth / 2 - MeasureText("HIT AND SUNK", 60) / 2,
                     screenHeight / 2 - 30, 60, BLUE);
        }
    }
    if (lost || won) {
        DrawRectangle(0, 0, screenWidth, screenHeight, Fade(BLACK, 0.4f));
    }
    if (lost)
        DrawText("YOU LOST", screenWidth / 2 - MeasureText("YOU LOST", 80) / 2, screenHeight / 2 - 40, 80,
                 RED);
    if (won)
        DrawText("YOU WON", screenWidth / 2 - MeasureText("YOU WON", 80) / 2, screenHeight / 2 - 40, 80,
                 GREEN);
}
// Initialize the window and fleet, then run the game loop.
int main() {

    Color c = GetColor(0x567683FF);
    Effect redScreen1 = {0};
    Effect redScreen2 = {0};
    Effect greenScreen = {0};
    greenScreen.once = true;
    redScreen2.once = true;

    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_HIGHDPI);
    InitWindow(screenWidth, screenHeight, "Battaglia Navale");
    SetTargetFPS(targetFps);

    InitTextures();

    // Assign each ship a unique tag and its starting position beside the board.
    int count = 0;

    for (int i = 0; i < 5; i++) {
        for (int j = 0; j < boatQuantities[i]; j++) {
            float len = (i + 1) * myGrid.cellSide;
            float x = screenWidth - len - 10 - j * (len + 10);
            boats.emplace_back(x, myGrid.cellSide + i * myGrid.cellSide + 10 * i, i + 1, 1, count,
                               textures[i]);
            boatIndexes.push_back('0' + count);
            count++;
        }
    }

    int bigFont = 80;
    int btnFont = myGrid.cellSide - 10;
    int smallFont = myGrid.cellSide - 20;
    float btnY = screenHeight - myGrid.cellSide * 2;

    TextButton joinButton = {screenWidth / 2 - (MeasureText("JOIN", bigFont) + 20) / 2.0f,
                             screenHeight / 2 - 45, bigFont, "JOIN"};
    TextButton hostButton = {screenWidth / 2 - (MeasureText("HOST", bigFont) + 20) / 2.0f,
                             screenHeight / 2 + 110, bigFont, "HOST"};

    TextButton readyButton = {screenWidth - MeasureText("READY", btnFont) - 30, btnY, btnFont, "READY"};
    TextButton sendButton = {screenWidth - MeasureText("SEND", btnFont) - 30, btnY, btnFont, "SEND"};
    TextButton unselectButton = {sendButton.bounds.x - MeasureText("UNSELECT", smallFont) - 30, btnY,
                                 smallFont, "UNSELECT"};

    InitGrid(myGrid);

    // Poll messages and draw the active screen once per frame.
    while (!WindowShouldClose()) {
        PollNetwork();
        BeginDrawing();
        ClearBackground(c);
        // Reset the session state when the connection closes.
        if (disconnected) {
            once = true;
            locked = false;
            selectedPos = false;
            menu = true;
            arrange = false;
            host = false;
            join = false;
            battle = false;
            ready = false;
            opponentReady = false;
            gotEnemyGrid = false;
            yourTurn = false;
            sunk = false;
            searching = false;
            listening = false;

            lastBeacon = -1;
            counter = 0;

            won = false;
            lost = false;

            sock.disconnect();
        }
        // Dispatch input and rendering to the current game screen.
        if (menu) {
            StartingMenu(joinButton, hostButton);
        } else if (arrange) {
            BoatArrangement(readyButton, redScreen1);
        } else if (host) {
            HostMenu();
        } else if (join) {
            JoinMenu();
        } else if (battle) {
            Battle(sendButton, unselectButton, redScreen2, greenScreen);
        }
        EndDrawing();
    }

    for (int i = 0; i < 5; i++) {
        UnloadTexture(textures[i]);
    }
    CloseWindow();
};

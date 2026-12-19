// Discord Rich Presence: what the player is doing, on their Discord profile ("World 1-3, 19 Star Medals"), through the
// Discord app's local connection (its IPC: \\.\pipe\discord-ipc-N on Windows, the discord-ipc-N socket in the runtime or
// temporary folder elsewhere, Flatpak's and Snap's included). No library: the protocol is a frame of an opcode, a length
// and JSON (0 handshake, 1 a command, 2 close, 3 ping, 4 pong). Nothing goes anywhere but the Discord app on this
// computer, and only while the player's "Discord Rich Presence" setting is on.
//   - the launcher: "In the launcher"; it lets go while the game runs (nl_discord_hold), whose own connection shows it;
//   - the game: the course or the world map (ReadPlace: from the game's own data in its memory, so right after a save
//     state too) and the file's Star Medals, with the time since the game started.
// The place also goes to the log on each change ("[state] place: World 1-3"), Rich Presence or not, on every platform: the
// bug reports say where a session was last (launcher.cpp Summarize).
// A connection lost or not there (Discord closed, not installed) is looked for again every 20 s. The log says when it
// connects, what it shows and why it stopped; never the Discord account's name. The Android app has none of it.
#include <algorithm>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <functional>
#include <iterator>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#elif !defined(__ANDROID__) && !defined(__SWITCH__)
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif
#include "nl.h"
#include "nl/overlay.h"
#include "cpu.h"
extern "C" {
#include "kernel.h"
}

#ifndef NL_UPDATE_REPO
#define NL_UPDATE_REPO "gminustwo/3DNewLand"
#endif
#ifndef NL_DISCORD_APP_ID
#define NL_DISCORD_APP_ID ""
#endif
#ifndef NL_DISCORD_INVITE
#define NL_DISCORD_INVITE ""
#endif

namespace {

// The worlds' courses in the game's order (its ObjectData/GameSystemDataTable.szs, CourseList.byml): eight a world, each by
// its kind there: a number (the "Normal" ones, counted as the game counts them), C a castle, A an airship, B Bowser's
// castle, k the last special course, m a Mystery Box, t a Toad House, p the warp pipe, - none. The ninth is World 8's
// second part (World 8-6 and its castle), the rest are Special 1 to 8.
constexpr const char* Worlds[] = {
    "p12m34tC", "p12m34tA", "p12t345A", "p1m2345A", "p1234t5C", "p123m45A", "p12t345A", "p12345-B", "p--6---B",
    "p12t34mC", "p123t45A", "p123m45A", "p123t45A", "p123m45C", "p123t45A", "p123m45C", "k123t45B",
};
constexpr int WorldCount = static_cast<int>(std::size(Worlds));

std::string WorldName(int world) {
    return world < 9 ? "World " + std::to_string(std::min(world, 7) + 1) : "Special " + std::to_string(world - 8);
}

std::string CourseName(int world, int course) {
    const std::string name = WorldName(world);
    switch (const char kind = Worlds[world][course]) {
    case 'C': return name + "-Castle";
    case 'A': return name + "-Airship";
    case 'B': return name + "-Bowser";
    case 'k': return name + "-Crown";
    case 'm': return name + " Mystery Box";
    case 't': return name + " Toad House";
    case 'p': case '-': return "the " + name + " map";
    default: return name + "-" + kind;
    }
}

// ---- where the player is, from the game's memory (the North American game's addresses, the running release's: release.h) ----
// The game's data (its getter: 0x25BB58's first two calls): +0x8 -> +0x148 the place chosen (+0x4 the world, +0x8 the
// course on its map, from 0), +0x20 the files (+0x4 their records, 0x60 bytes each, +0x8 the one played; a record's
// +0x40 its Star Medals, counted again by 0x138F90), +0x24 the course (+0x20 its stage's name, +0x24 its number:
// world x 8 + course; -1 on a world map). The two objects' virtual tables say that they are what they should be.
struct Place {
    std::string name;   // "World 1-3", "the World 1 map", "the title screen"; "" not known (the game still starting)
    int medals = 0;
};

bool Valid(uint32_t address) { return address >= 0x00100000 && !(address & 3) && k_region_state(address) != 0; }
uint32_t At(uint32_t object, uint32_t offset) { return Valid(object) && Valid(object + offset) ? rd32(object + offset) : 0; }

Place ReadPlace() {
    static GameAddrOnce System{0x3E23C4}, DataVtable{0x3C47A8}, ChosenVtable{0x3D059C};
    Place place;
    const uint32_t data = At(At(At(At(At(System, 0), 0x14), 0x1C), 0x90), 0x1B0);
    if (At(data, 0) != DataVtable) return place;
    // (the Korean and Taiwanese games' object is a word longer before it)
    const uint32_t chosen = At(At(data, 8), g_release == NL_KOREA || g_release == NL_TAIWAN ? 0x14C : 0x148), files = At(data, 0x20), course = At(data, 0x24);
    if (At(chosen, 0) != ChosenVtable || !Valid(course + 0x24)) return place;

    char scene[64];   // the stage read last: the opening and the ending play with the map's or the last course's data
    nl_scene_name(scene, sizeof scene);
    const auto is = [](const char* text, const char* start) { return !std::strncmp(text, start, std::strlen(start)); };
    if (is(scene, "DemoOpening")) return place.name = "the opening", place;
    if (is(scene, "DemoBeforeEnding") || is(scene, "DemoEndRoll") || is(scene, "DemoLastLetter")) return place.name = "the ending", place;

    const uint32_t stage = At(course, 0x20);
    char name[16]{};
    if (stage >= 0x00100000 && k_region_state(stage) && k_region_state(stage + sizeof name))
        for (std::size_t i = 0; i + 1 < sizeof name && (name[i] = static_cast<char>(rd8(stage + i))); ++i) {}
    if (is(name, "Title")) return place.name = "the title screen", place;

    const int number = static_cast<int>(At(course, 0x24)), world = static_cast<int>(At(chosen, 4));
    if (number >= 0 && number < WorldCount * 8) place.name = CourseName(number / 8, number % 8);
    else if (number == -1 && world >= 0 && world < WorldCount) place.name = "the " + WorldName(world) + " map";
    else return place;

    const uint32_t file = At(files, 8), records = At(files, 4);
    if (file < 8 && Valid(records + file * 0x60 + 0x40)) place.medals = std::clamp<int>(static_cast<int16_t>(rd16(records + file * 0x60 + 0x40)), 0, 999);
    return place;
}

// The place now, its changes in the log (the main thread)
Place NewPlace() {
    static std::string told;
    Place place = ReadPlace();
    if (!place.name.empty() && place.name != told) {
        told = place.name;
        std::fprintf(stderr, "[state] place: %s\n", told.c_str());
    }
    return place;
}

#if !defined(__ANDROID__) && !defined(__SWITCH__)

std::string Json(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); out += b; }
        else out += static_cast<char>(c);
    }
    return out + "\"";
}

// ---- the connection to the Discord app ----
enum Op : uint32_t { Handshake = 0, Frame = 1, Close = 2, Ping = 3, Pong = 4 };

struct Connection {
#ifdef _WIN32
    HANDLE pipe = INVALID_HANDLE_VALUE;
    bool Open() const { return pipe != INVALID_HANDLE_VALUE; }
#else
    int fd = -1;
    bool Open() const { return fd >= 0; }
#endif
    std::string in;   // bytes read, not yet a whole frame

    void Shut() {
#ifdef _WIN32
        if (pipe != INVALID_HANDLE_VALUE) CloseHandle(pipe);
        pipe = INVALID_HANDLE_VALUE;
#else
        if (fd >= 0) close(fd);
        fd = -1;
#endif
        in.clear();
    }

    bool Connect() {
#ifdef _WIN32
        static const char* const test = std::getenv("PWR_NL_DISCORD_IPC");   // (a test's own server, by its number)
        for (int i = test ? std::atoi(test) : 0, end = test ? i + 1 : 10; i < end; ++i) {
            wchar_t name[64];
            std::swprintf(name, 64, L"\\\\.\\pipe\\discord-ipc-%d", i);
            pipe = CreateFileW(name, GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (pipe != INVALID_HANDLE_VALUE) return true;
        }
        return false;
#else
        // the runtime folder, else the temporary ones; the app there, or as Flatpak (Discord, Vesktop) or Snap runs it
        std::vector<std::string> bases;
        for (const char* var : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"})
            if (const char* v = std::getenv(var); v && *v) bases.emplace_back(v);
        bases.emplace_back("/tmp");
        static constexpr const char* Subfolders[] = {"", "app/com.discordapp.Discord/", "app/dev.vencord.Vesktop/",
                                                     "snap.discord/", ".flatpak/com.discordapp.Discord/xdg-run/",
                                                     "app/com.discordapp.DiscordCanary/", "snap.discord-canary/"};
        for (const auto& base : bases)
            for (const char* sub : Subfolders)
                for (int i = 0; i < 10; ++i) {
                    std::string path = base;
                    if (path.back() != '/') path += '/';
                    path += std::string(sub) + "discord-ipc-" + std::to_string(i);
                    sockaddr_un address{};
                    address.sun_family = AF_UNIX;
                    if (path.size() >= sizeof address.sun_path) continue;
                    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
                    const int s = socket(AF_UNIX, SOCK_STREAM, 0);
                    if (s < 0) return false;
#ifdef __APPLE__
                    const int one = 1;
                    setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof one);
#endif
                    if (connect(s, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0) {
                        fd = s;
                        return true;
                    }
                    close(s);
                }
        return false;
#endif
    }

    bool Send(uint32_t op, const std::string& json) {
        std::string frame(8, '\0');
        const uint32_t length = static_cast<uint32_t>(json.size());
        std::memcpy(&frame[0], &op, 4);   // (little-endian: every platform here)
        std::memcpy(&frame[4], &length, 4);
        frame += json;
        std::size_t done = 0;
        while (done < frame.size()) {
#ifdef _WIN32
            DWORD n = 0;
            if (!WriteFile(pipe, frame.data() + done, static_cast<DWORD>(frame.size() - done), &n, nullptr) || !n) {
                Shut();
                return false;
            }
#else
#ifdef MSG_NOSIGNAL
            const ssize_t n = send(fd, frame.data() + done, frame.size() - done, MSG_NOSIGNAL);
#else
            const ssize_t n = send(fd, frame.data() + done, frame.size() - done, 0);
#endif
            if (n <= 0) {
                Shut();
                return false;
            }
#endif
            done += static_cast<std::size_t>(n);
        }
        return true;
    }

    // What has come in, without waiting (up to `wait_ms` for the first byte); false once the connection is gone
    bool Read(int wait_ms) {
        char buf[4096];
        for (int waited = 0;;) {
#ifdef _WIN32
            DWORD available = 0;   // (only this thread uses the pipe: no read of its own is pending behind this)
            if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) { Shut(); return false; }
            if (available) {
                DWORD n = 0;
                if (!ReadFile(pipe, buf, std::min<DWORD>(available, sizeof buf), &n, nullptr) || !n) { Shut(); return false; }
                in.append(buf, n);
                continue;
            }
#else
            pollfd p{fd, POLLIN, 0};
            const int ready = poll(&p, 1, 0);
            if (ready > 0) {
                const ssize_t n = recv(fd, buf, sizeof buf, 0);
                if (n <= 0) { Shut(); return false; }
                in.append(buf, static_cast<std::size_t>(n));
                continue;
            }
            if (ready < 0) { Shut(); return false; }
#endif
            if (waited >= wait_ms) return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            waited += 20;
        }
    }

    // The next whole frame read, if one is there
    bool Next(uint32_t& op, std::string& json) {
        if (in.size() < 8) return false;
        uint32_t length;
        std::memcpy(&op, in.data(), 4);
        std::memcpy(&length, in.data() + 4, 4);
        if (length > (1u << 20)) { Shut(); return false; }   // not Discord's
        if (in.size() < 8 + length) return false;
        json = in.substr(8, length);
        in.erase(0, 8 + length);
        return true;
    }
};

// "key":"value" in a frame's JSON (the first one), for the log; "" when not there
std::string Field(const std::string& json, const char* key) {
    const std::string k = std::string("\"") + key + "\"";
    const auto at = json.find(k);
    if (at == std::string::npos) return {};
    auto v = json.find_first_not_of(" :", at + k.size());
    if (v == std::string::npos) return {};
    if (json[v] == '"') {
        const auto end = json.find('"', v + 1);
        return end == std::string::npos ? std::string{} : json.substr(v + 1, end - v - 1);
    }
    const auto end = json.find_first_of(",}", v);
    return json.substr(v, end == std::string::npos ? std::string::npos : end - v);
}

// ---- what is shown ----
struct Wanted {
    bool launcher = false;
    bool held = false;
    Place place;
};

std::mutex lock;
std::condition_variable wake;
Wanted wanted;
bool started = false, stopping = false;
std::thread worker;
std::int64_t start_time = 0;   // the program's start, for "elapsed"

bool Enabled() {
    return NL::GetOverlay().GetPlayerSettings().discord_presence;
}

// The activity's JSON and its words for the log, from what is wanted
std::string Activity(const Wanted& w, std::string& said) {
    std::string details, state;
    if (w.launcher) {
        details = "In the launcher";
    } else {
        details = w.place.name.empty() ? "Starting the game" : w.place.name;   // ("the World 1 map": "World 1 map")
        if (details.rfind("the ", 0) == 0) details.erase(0, 4);
        details[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(details[0])));
        if (w.place.medals > 0) state = std::to_string(w.place.medals) + (w.place.medals == 1 ? " Star Medal" : " Star Medals");
    }
    said = details + (state.empty() ? "" : ", " + state);
    std::string a = "{\"details\":" + Json(details);
    if (!state.empty()) a += ",\"state\":" + Json(state);
    if (!w.launcher && start_time) a += ",\"timestamps\":{\"start\":" + std::to_string(start_time) + "}";
    // (no picture of its own: Discord shows the application's icon)
    a += ",\"buttons\":[{\"label\":\"Get 3DNewLand\",\"url\":" + Json("https://github.com/" NL_UPDATE_REPO) + "}";
    if (*NL_DISCORD_INVITE) a += ",{\"label\":\"Join the Discord\",\"url\":" + Json(NL_DISCORD_INVITE) + "}";
    a += "]}";
    return a;
}

std::string Command(const std::string& activity) {   // SET_ACTIVITY; no activity clears it
    static unsigned nonce = 0;
#ifdef _WIN32
    const unsigned long pid = GetCurrentProcessId();
#else
    const unsigned long pid = static_cast<unsigned long>(getpid());
#endif
    std::string args = "{\"pid\":" + std::to_string(pid);
    if (!activity.empty()) args += ",\"activity\":" + activity;
    return "{\"cmd\":\"SET_ACTIVITY\",\"args\":" + args + "},\"nonce\":\"" + std::to_string(++nonce) + "\"}";
}

void Work() {
    using Clock = std::chrono::steady_clock;
    Connection c;
    Clock::time_point next_try{}, last_sent{};
    std::string shown;          // the activity sent last ("" none)
    bool told_missing = false, told_off = false, told_taken = false;
    int failures = 0;           // handshakes refused in a row (a wrong application ID: looked for less often)
    for (;;) {
        Wanted w;
        {
            std::unique_lock hold{lock};
            wake.wait_for(hold, std::chrono::seconds(1));
            if (stopping) break;
            w = wanted;
        }
        const auto now = Clock::now();
        const bool enabled = Enabled() && !w.held;
        if (!enabled) {
            if (c.Open()) {
                c.Send(Frame, Command(""));
                c.Shut();
                std::fprintf(stderr, "discord: %s\n", w.held ? "the game shows its own Rich Presence: the launcher's cleared"
                                                             : "Rich Presence turned off: cleared");
            } else if (!told_off && !w.held) {
                std::fprintf(stderr, "discord: Rich Presence is off (the Game tab's Discord Rich Presence)\n");
            }
            told_off = !w.held;
            shown.clear();
            continue;
        }
        told_off = false;
        if (!c.Open()) {
            if (now < next_try) continue;
            next_try = now + std::chrono::seconds(failures >= 3 ? 120 : 20);
            if (!c.Connect()) {
                if (!told_missing) std::fprintf(stderr, "discord: no Discord app running on this computer (looked for every 20 s)\n");
                told_missing = true;
                continue;
            }
            // the handshake, then READY (or a close that says why not)
            bool ready = false;
            std::string why;
            if (c.Send(Handshake, "{\"v\":1,\"client_id\":" + Json(NL_DISCORD_APP_ID) + "}")) {
                for (int waited = 0; waited < 5000 && c.Open() && !ready && why.empty(); waited += 100) {
                    c.Read(100);
                    uint32_t op;
                    std::string json;
                    while (c.Next(op, json)) {
                        if (op == Frame && Field(json, "evt") == "READY") ready = true;
                        else if (op == Close || Field(json, "evt") == "ERROR") why = Field(json, "message") + " (" + Field(json, "code") + ")";
                    }
                }
            }
            if (!ready) {
                c.Shut();
                failures++;
                std::fprintf(stderr, "discord: the Discord app did not take the connection%s%s\n", why.empty() ? "" : ": ", why.c_str());
                continue;
            }
            failures = 0;
            told_missing = false;
            told_taken = false;
            shown.clear();
            std::fprintf(stderr, "discord: connected to the Discord app: Rich Presence on\n");
        }
        // what came in: pings answered, a close or an error said once
        if (!c.Read(0)) {
            std::fprintf(stderr, "discord: the Discord app closed the connection (looked for again in 20 s)\n");
            next_try = now + std::chrono::seconds(20);
            continue;
        }
        uint32_t op;
        std::string json;
        while (c.Next(op, json)) {
            if (op == Ping) c.Send(Pong, json);
            else if (op == Close) {
                std::fprintf(stderr, "discord: the Discord app closed the connection: %s\n", Field(json, "message").c_str());
                c.Shut();
            } else if (Field(json, "evt") == "ERROR") {
                static int told = 0;
                if (told++ < 5) std::fprintf(stderr, "discord: the Discord app refused the presence: %s (%s)\n",
                                             Field(json, "message").c_str(), Field(json, "code").c_str());
            } else if (Field(json, "cmd") == "SET_ACTIVITY" && !told_taken && !shown.empty()) {
                told_taken = true;   // (once a connection)
                std::fprintf(stderr, "discord: the Discord app shows it\n");
            }
        }
        if (!c.Open()) { next_try = now + std::chrono::seconds(20); continue; }
        std::string said;
        const std::string activity = Activity(w, said);
        // Discord takes 5 updates in 20 s: one every 4 s at most, the latest
        if (activity != shown && now - last_sent >= std::chrono::seconds(4)) {
            if (c.Send(Frame, Command(activity))) {
                shown = activity;
                last_sent = now;
                std::fprintf(stderr, "discord: showing \"%s\"\n", said.c_str());
            }
        }
    }
    if (c.Open()) {   // the end: the presence cleared (Discord also clears it when the connection closes)
        c.Send(Frame, Command(""));
        c.Read(200);
        c.Shut();
    }
}

void Change(const std::function<void(Wanted&)>& edit) {
    std::scoped_lock hold{lock};
    edit(wanted);
    wake.notify_one();
}

#endif // !__ANDROID__ && !__SWITCH__

} // namespace

#if defined(__ANDROID__) || defined(__SWITCH__)
extern "C" void nl_discord_start(int) {}
extern "C" void nl_discord_hold(int) {}
extern "C" void nl_discord_tick(void) { NewPlace(); }
extern "C" void nl_discord_stop(void) {}
#else

extern "C" void nl_discord_start(int launcher) {
    if (!*NL_DISCORD_APP_ID || std::getenv("NL_NO_DISCORD")) return;   // (a build without an application; tests)
    std::scoped_lock hold{lock};
    if (started) return;
    started = true;
    wanted.launcher = launcher != 0;
    start_time = static_cast<std::int64_t>(std::time(nullptr));
    worker = std::thread(Work);
}

extern "C" void nl_discord_hold(int held) {
    Change([held](Wanted& w) { w.held = held != 0; });
}

extern "C" void nl_discord_tick(void) {
    Place place = NewPlace();
    std::scoped_lock hold{lock};
    if (!started || wanted.launcher) return;
    if (place.name == wanted.place.name && place.medals == wanted.place.medals) return;
    wanted.place = std::move(place);
    wake.notify_one();
}

extern "C" void nl_discord_stop(void) {
    {
        std::scoped_lock hold{lock};
        if (!started) return;
        stopping = true;
        wake.notify_one();
    }
    if (worker.joinable()) worker.join();
}
#endif

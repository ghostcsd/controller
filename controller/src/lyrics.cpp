// Reads the playing song from Windows media controls and gets timed lyrics from lrclib.net.
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Web.Http.h>
#include <winrt/Windows.Web.Http.Headers.h>
#include <winrt/Windows.Data.Json.h>
#include <imgui.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include "lyrics.h"

using namespace winrt;
using namespace winrt::Windows::Media::Control;
using namespace winrt::Windows::Data::Json;
using namespace winrt::Windows::Web::Http;
using Clock = std::chrono::steady_clock;

namespace {
struct Line { double time; std::string text; };
struct State {
    std::string song, status = "Waiting for Spotify...";
    std::vector<Line> lines;
    double position = 0; bool playing = false; Clock::time_point read = Clock::now();
} state;
std::mutex lock;
std::thread worker;
std::atomic<bool> quit{false};

std::vector<Line> Parse(const std::string& lrc) {
    std::vector<Line> out;
    for (size_t at = 0; at < lrc.size();) {
        size_t end = lrc.find('\n', at);
        if (end == std::string::npos) end = lrc.size();
        std::string row = lrc.substr(at, end - at);
        int minutes; float seconds; size_t close = row.find(']');
        if (close != std::string::npos && sscanf_s(row.c_str(), "[%d:%f", &minutes, &seconds) == 2)
            out.push_back({minutes * 60.0 + seconds, row.substr(close + 1)});
        at = end + 1;
    }
    return out;
}

std::vector<Line> Fetch(HttpClient const& http, hstring const& artist, hstring const& title) {
    using winrt::Windows::Foundation::Uri;
    Uri url(L"https://lrclib.net/api/search?track_name=" + Uri::EscapeComponent(title)
            + L"&artist_name=" + Uri::EscapeComponent(artist));
    for (auto const& value : JsonArray::Parse(http.GetStringAsync(url).get())) {
        JsonObject item = value.GetObject();
        if (item.HasKey(L"syncedLyrics") && item.GetNamedValue(L"syncedLyrics").ValueType() == JsonValueType::String)
            return Parse(to_string(item.GetNamedString(L"syncedLyrics")));
    }
    return {};
}

void Poll(GlobalSystemMediaTransportControlsSessionManager const& manager, HttpClient const& http) {
    for (auto const& session : manager.GetSessions()) {
        if (std::wstring(session.SourceAppUserModelId()).find(L"Spotify") == std::wstring::npos) continue;
        auto info = session.TryGetMediaPropertiesAsync().get();
        auto timeline = session.GetTimelineProperties();
        bool playing = session.GetPlaybackInfo().PlaybackStatus()
            == GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing;
        double position = std::chrono::duration<double>(timeline.Position()).count();
        if (playing) position += std::chrono::duration<double>(winrt::clock::now() - timeline.LastUpdatedTime()).count();
        std::string song = to_string(info.Artist()) + " - " + to_string(info.Title());
        bool changed;
        {
            std::lock_guard g(lock);
            changed = song != state.song;
            state.position = position; state.playing = playing; state.read = Clock::now();
            if (changed) { state.song = song; state.lines.clear(); state.status = "Searching lyrics..."; }
        }
        if (changed) {
            std::vector<Line> lines;
            try { lines = Fetch(http, info.Artist(), info.Title()); } catch (...) {}
            std::lock_guard g(lock);
            state.status = lines.empty() ? "No timed lyrics found" : "";
            state.lines = std::move(lines);
        }
        return;
    }
    std::lock_guard g(lock);
    state.song.clear(); state.lines.clear(); state.status = "Waiting for Spotify...";
}

void Run() {
    init_apartment();
    try {
        auto manager = GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
        HttpClient http;
        http.DefaultRequestHeaders().UserAgent().TryParseAdd(L"Controller/1.0");
        while (!quit) {
            try { Poll(manager, http); } catch (...) {}
            for (int i = 0; i < 10 && !quit; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    } catch (...) {
        std::lock_guard g(lock);
        state.status = "Windows media controls unavailable";
    }
    clear_factory_cache();
    uninit_apartment();
}

void Centered(const char* text, float y, ImU32 color, float size) {
    ImVec2 s = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0, text);
    ImVec2 p{(ImGui::GetIO().DisplaySize.x - s.x) / 2, y};
    ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, {p.x + 1, p.y + 1}, IM_COL32(0, 0, 0, 220), text);
    ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, p, color, text);
}
} // namespace

void lyrics::Draw(bool enabled) {
    if (!enabled) return;
    if (!worker.joinable()) worker = std::thread(Run); // never blocks the game
    std::lock_guard g(lock);
    double now = state.position;
    if (state.playing) now += std::chrono::duration<double>(Clock::now() - state.read).count();
    float y = ImGui::GetIO().DisplaySize.y * 0.68f;
    const ImU32 dim = IM_COL32(200, 195, 210, 150), bright = IM_COL32(220, 160, 255, 255);
    Centered(state.song.c_str(), y - 52, dim, 15);
    if (state.lines.empty()) { Centered(state.status.c_str(), y, dim, 19); return; }
    int i = -1;
    while (i + 1 < int(state.lines.size()) && state.lines[i + 1].time <= now) ++i;
    if (i > 0) Centered(state.lines[i - 1].text.c_str(), y - 24, dim, 17);
    if (i >= 0) Centered(state.lines[i].text.c_str(), y, bright, 24);
    if (i + 1 < int(state.lines.size())) Centered(state.lines[i + 1].text.c_str(), y + 30, dim, 17);
}

void lyrics::Stop() {
    quit = true;
    if (worker.joinable()) worker.join();
}

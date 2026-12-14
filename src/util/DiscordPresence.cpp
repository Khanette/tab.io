#include "DiscordPresence.h"
#include <chrono>
#include <cstring>
#include <vector>

#if JUCE_WINDOWS
  #ifndef WIN32_LEAN_AND_MEAN
    #define WIN32_LEAN_AND_MEAN
  #endif
  #include <windows.h>
#endif

namespace notate {

static bool isValidDiscordAppId(const juce::String& id) {
    auto trimmed = id.trim();
    if (trimmed.length() < 15 || trimmed.length() > 24)
        return false;
    for (int i = 0; i < trimmed.length(); ++i) {
        if (!juce::CharacterFunctions::isDigit(trimmed[i]))
            return false;
    }
    return true;
}

DiscordPresenceManager::DiscordPresenceManager() {
    sessionStartEpochSec = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
}

DiscordPresenceManager::~DiscordPresenceManager() {
    stop();
}

void DiscordPresenceManager::start() {
    if (workerThread.joinable())
        return;
    stopRequested.store(false, std::memory_order_release);
    workerThread = std::thread([this]() { workerLoop(); });
}

void DiscordPresenceManager::stop() {
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        stopRequested.store(true, std::memory_order_release);
    }
    wakeCv.notify_all();
    if (workerThread.joinable())
        workerThread.join();
}

void DiscordPresenceManager::applyConfig(const DiscordRpcConfig& cfg) {
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        currentConfig = cfg;
        configDirty = true;
        activityDirty = true;
        ++activityGeneration;
    }
    wakeCv.notify_all();
}

void DiscordPresenceManager::updateActivity(const DiscordActivitySnapshot& snapshot, bool forceImmediate) {
    bool notify = false;
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        if (forceImmediate || snapshot != latestSnapshot) {
            latestSnapshot = snapshot;
            activityDirty = true;
            ++activityGeneration;
            if (forceImmediate) {
                immediateActivityRequested = true;
                notify = true;
            }
        }
    }
    if (notify)
        wakeCv.notify_all();
}

void DiscordPresenceManager::requestReconnect() {
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        reconnectRequested = true;
        configDirty = true;
        activityDirty = true;
    }
    wakeCv.notify_all();
}

juce::String DiscordPresenceManager::getConnectedUser() const {
    std::lock_guard<std::mutex> lk(stateMutex);
    return connectedUsername;
}

juce::String DiscordPresenceManager::getLastError() const {
    std::lock_guard<std::mutex> lk(stateMutex);
    return lastErrorText;
}

#if JUCE_WINDOWS
static HANDLE toHandle(void* p) {
    return p ? reinterpret_cast<HANDLE>(p) : INVALID_HANDLE_VALUE;
}
#endif

bool DiscordPresenceManager::writeFrame(uint32_t opcode, const std::string& utf8Json) {
#if JUCE_WINDOWS
    HANDLE h = toHandle(pipeHandle);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    uint32_t len = static_cast<uint32_t>(utf8Json.size());
    std::vector<uint8_t> packet(8 + len);
    std::memcpy(packet.data(), &opcode, 4);
    std::memcpy(packet.data() + 4, &len, 4);
    if (len > 0)
        std::memcpy(packet.data() + 8, utf8Json.data(), len);

    DWORD written = 0;
    BOOL ok = WriteFile(h, packet.data(), static_cast<DWORD>(packet.size()), &written, nullptr);
    return ok && written == static_cast<DWORD>(packet.size());
#else
    (void)opcode; (void)utf8Json;
    return false;
#endif
}

bool DiscordPresenceManager::readFrameWithTimeout(uint32_t& outOpcode, std::string& outPayload, int timeoutMs) {
#if JUCE_WINDOWS
    HANDLE h = toHandle(pipeHandle);
    if (h == INVALID_HANDLE_VALUE)
        return false;

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (std::chrono::steady_clock::now() < deadline) {
        if (stopRequested.load(std::memory_order_acquire))
            return false;

        DWORD avail = 0;
        if (!PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr))
            return false;

        if (avail >= 8) {
            uint32_t header[2] = { 0, 0 };
            DWORD got = 0;
            if (!ReadFile(h, header, 8, &got, nullptr) || got != 8)
                return false;

            outOpcode = header[0];
            uint32_t len = header[1];
            if (len > 256 * 1024)
                return false;

            outPayload.assign(len, '\0');
            DWORD totalRead = 0;
            while (totalRead < len) {
                DWORD chunk = 0;
                if (!ReadFile(h, &outPayload[totalRead], len - totalRead, &chunk, nullptr) || chunk == 0)
                    return false;
                totalRead += chunk;
            }
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
#else
    (void)outOpcode; (void)outPayload; (void)timeoutMs;
    return false;
#endif
}

void DiscordPresenceManager::drainIncomingFrames() {
#if JUCE_WINDOWS
    HANDLE h = toHandle(pipeHandle);
    if (h == INVALID_HANDLE_VALUE)
        return;

    for (int guard = 0; guard < 16; ++guard) {
        DWORD avail = 0;
        if (!PeekNamedPipe(h, nullptr, 0, nullptr, &avail, nullptr)) {
            closePipe(false);
            return;
        }
        if (avail < 8)
            break;

        uint32_t op = 0;
        std::string payload;
        if (!readFrameWithTimeout(op, payload, 100)) {
            closePipe(false);
            return;
        }
        if (op == 3) { // PING -> respond with PONG
            writeFrame(4, payload);
        } else if (op == 2) { // CLOSE from Discord
            closePipe(false);
            return;
        }
    }
#endif
}

void DiscordPresenceManager::closePipe(bool sendClearFirst) {
#if JUCE_WINDOWS
    HANDLE h = toHandle(pipeHandle);
    if (h != INVALID_HANDLE_VALUE) {
        if (sendClearFirst) {
            auto* root = new juce::DynamicObject();
            root->setProperty("cmd", "SET_ACTIVITY");
            auto* args = new juce::DynamicObject();
            args->setProperty("pid", static_cast<int>(GetCurrentProcessId()));
            args->setProperty("activity", juce::var()); // null clears activity immediately
            root->setProperty("args", juce::var(args));
            root->setProperty("nonce", juce::Uuid().toString());
            writeFrame(1, juce::JSON::toString(juce::var(root), true).toStdString());
            writeFrame(2, "{}");
        }
        CloseHandle(h);
        pipeHandle = nullptr;
    }
#else
    (void)sendClearFirst;
#endif
    activeAppIdOnPipe.clear();
    std::lock_guard<std::mutex> lk(stateMutex);
    connectedUsername.clear();
}

bool DiscordPresenceManager::tryOpenAndHandshake(const juce::String& appId) {
#if JUCE_WINDOWS
    closePipe(false);

    HANDLE opened = INVALID_HANDLE_VALUE;
    for (int slot = 0; slot < 10; ++slot) {
        std::wstring pipeName = L"\\\\.\\pipe\\discord-ipc-" + std::to_wstring(slot);
        HANDLE h = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            opened = h;
            break;
        }
    }

    if (opened == INVALID_HANDLE_VALUE) {
        std::lock_guard<std::mutex> lk(stateMutex);
        lastErrorText = "Discord desktop client not detected.";
        return false;
    }

    pipeHandle = reinterpret_cast<void*>(opened);

    // Send IPC Handshake (opcode 0)
    auto* hs = new juce::DynamicObject();
    hs->setProperty("v", 1);
    hs->setProperty("client_id", appId.trim());
    if (!writeFrame(0, juce::JSON::toString(juce::var(hs), true).toStdString())) {
        closePipe(false);
        std::lock_guard<std::mutex> lk(stateMutex);
        lastErrorText = "Failed to send handshake to Discord.";
        return false;
    }

    uint32_t respOp = 0;
    std::string respJson;
    if (!readFrameWithTimeout(respOp, respJson, 1800) || respOp == 2) {
        closePipe(false);
        std::lock_guard<std::mutex> lk(stateMutex);
        lastErrorText = "Discord rejected handshake (check Application ID).";
        return false;
    }

    juce::String userDisplay;
    auto parsed = juce::JSON::parse(juce::String::fromUTF8(respJson.data(), static_cast<int>(respJson.size())));
    if (auto* obj = parsed.getDynamicObject()) {
        if (auto* data = obj->getProperty("data").getDynamicObject()) {
            if (auto* user = data->getProperty("user").getDynamicObject()) {
                auto globalName = user->getProperty("global_name").toString().trim();
                auto uname = user->getProperty("username").toString().trim();
                userDisplay = globalName.isNotEmpty() ? globalName : uname;
            }
        }
    }

    activeAppIdOnPipe = appId.trim();
    {
        std::lock_guard<std::mutex> lk(stateMutex);
        connectedUsername = userDisplay;
        lastErrorText.clear();
    }
    return true;
#else
    (void)appId;
    return false;
#endif
}

bool DiscordPresenceManager::sendSetActivity(const DiscordRpcConfig& cfg, const DiscordActivitySnapshot& snap) {
#if JUCE_WINDOWS
    auto* activity = new juce::DynamicObject();

    juce::String details;
    juce::String state;

    if (snap.onWelcomeScreen) {
        details = "Browsing Tabs & Projects";
        state = "tab.io Guitar Tab & VST Studio";
    } else {
        juce::String verb = snap.isPlaying ? "Playing" : "Editing";
        juce::String title = cfg.showSongTitle
            ? (snap.songTitle.trim().isNotEmpty() ? snap.songTitle.trim() : juce::String("Untitled Tab"))
            : juce::String("Private Project");
        details = verb + ": " + title + " (" + juce::String(static_cast<int>(std::round(snap.tempoBpm))) + " BPM)";

        if (cfg.showTrackAndVst) {
            juce::String trPart = snap.trackName.trim().isNotEmpty() ? snap.trackName.trim() : juce::String("Guitar");
            juce::String barPart = "Bar " + juce::String(std::max(1, snap.currentBar)) + "/" + juce::String(std::max(1, snap.totalBars));
            if (snap.vstName.trim().isNotEmpty())
                state = trPart + " | " + barPart + " | " + snap.vstName.trim();
            else
                state = trPart + " | " + barPart;
        } else {
            state = "Bar " + juce::String(std::max(1, snap.currentBar)) + "/" + juce::String(std::max(1, snap.totalBars));
        }
    }

    // Discord strictly caps details & state at 128 UTF-8 bytes (important for Turkish / multi-byte titles!)
    auto truncateUtf8 = [](juce::String s, size_t maxBytes) {
        if (s.getNumBytesAsUTF8() <= maxBytes) return s;
        while (s.isNotEmpty() && s.getNumBytesAsUTF8() + 3 > maxBytes)
            s = s.dropLastCharacters(1);
        return s + "...";
    };
    details = truncateUtf8(details, 126);
    state = truncateUtf8(state, 126);

    activity->setProperty("details", details);
    activity->setProperty("state", state);

    if (cfg.showElapsedTime) {
        auto* ts = new juce::DynamicObject();
        ts->setProperty("start", static_cast<juce::int64>(sessionStartEpochSec));
        activity->setProperty("timestamps", juce::var(ts));
    }

    auto* assets = new juce::DynamicObject();
    auto imgKey = cfg.largeImageKey.trim().isNotEmpty() ? cfg.largeImageKey.trim() : juce::String("tab_io_logo");
    assets->setProperty("large_image", imgKey);
    assets->setProperty("large_text", "tab.io - Guitar Tab & Real-Time VST Studio");
    activity->setProperty("assets", juce::var(assets));

    auto* args = new juce::DynamicObject();
    args->setProperty("pid", static_cast<int>(GetCurrentProcessId()));
    args->setProperty("activity", juce::var(activity));

    auto* root = new juce::DynamicObject();
    root->setProperty("cmd", "SET_ACTIVITY");
    root->setProperty("args", juce::var(args));
    root->setProperty("nonce", juce::Uuid().toString());

    return writeFrame(1, juce::JSON::toString(juce::var(root), true).toStdString());
#else
    (void)cfg; (void)snap;
    return false;
#endif
}

void DiscordPresenceManager::workerLoop() {
    auto lastSendTime = std::chrono::steady_clock::now() - std::chrono::seconds(10);
    auto lastReconnectAttempt = std::chrono::steady_clock::now() - std::chrono::seconds(10);

    while (!stopRequested.load(std::memory_order_acquire)) {
        DiscordRpcConfig cfg;
        DiscordActivitySnapshot snap;
        bool needConfig = false;
        bool needActivity = false;
        bool immediateAct = false;
        bool forceReconn = false;
        uint64_t snapGen = 0;

        {
            std::unique_lock<std::mutex> lk(stateMutex);
            wakeCv.wait_for(lk, std::chrono::milliseconds(1500), [&]() {
                return stopRequested.load(std::memory_order_acquire)
                    || configDirty || reconnectRequested || immediateActivityRequested;
            });
            if (stopRequested.load(std::memory_order_acquire))
                break;

            cfg = currentConfig;
            snap = latestSnapshot;
            needConfig = configDirty;
            needActivity = activityDirty;
            immediateAct = immediateActivityRequested;
            forceReconn = reconnectRequested;
            snapGen = activityGeneration;
            configDirty = false;
            immediateActivityRequested = false;
            reconnectRequested = false;
        }

        if (!cfg.enabled) {
            if (pipeHandle != nullptr)
                closePipe(true);
            connState.store(ConnectionState::Disabled, std::memory_order_release);
            continue;
        }

        if (!isValidDiscordAppId(cfg.applicationId)) {
            if (pipeHandle != nullptr)
                closePipe(true);
            connState.store(ConnectionState::MissingAppId, std::memory_order_release);
            continue;
        }

        // Reconnect if appId changed or explicitly requested
        if (forceReconn || (pipeHandle != nullptr && activeAppIdOnPipe != cfg.applicationId.trim())) {
            closePipe(true);
            needActivity = true;
        }

        // Attempt connection if pipe is closed
        if (pipeHandle == nullptr) {
            auto now = std::chrono::steady_clock::now();
            if (forceReconn || needConfig || (now - lastReconnectAttempt) >= std::chrono::seconds(5)) {
                lastReconnectAttempt = now;
                if (tryOpenAndHandshake(cfg.applicationId)) {
                    connState.store(ConnectionState::Connected, std::memory_order_release);
                    needActivity = true;
                } else {
                    connState.store(ConnectionState::WaitingForDiscord, std::memory_order_release);
                    continue;
                }
            } else {
                continue;
            }
        }

        // Keep pipe healthy (respond to PING / detect Discord quit)
        drainIncomingFrames();
        if (pipeHandle == nullptr) {
            connState.store(ConnectionState::WaitingForDiscord, std::memory_order_release);
            continue;
        }

        // Throttle SET_ACTIVITY pushes to avoid Discord IPC rate limits (~2.5s minimum unless forced)
        auto now = std::chrono::steady_clock::now();
        if (needActivity && (forceReconn || needConfig || immediateAct || (now - lastSendTime) >= std::chrono::milliseconds(2500))) {
            if (sendSetActivity(cfg, snap)) {
                lastSendTime = now;
                std::lock_guard<std::mutex> lk(stateMutex);
                if (activityGeneration == snapGen)
                    activityDirty = false;
            } else {
                closePipe(false);
                connState.store(ConnectionState::WaitingForDiscord, std::memory_order_release);
            }
        }
    }

    // Clear activity cleanly on exit
    closePipe(true);
}

} // namespace notate

#pragma once

#include "../ui/Localization.h"
#include <juce_core/juce_core.h>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

namespace notate {

struct DiscordActivitySnapshot {
    bool onWelcomeScreen = true;
    bool isPlaying = false;
    juce::String songTitle;
    double tempoBpm = 120.0;
    juce::String trackName;
    juce::String vstName;
    bool isDrums = false;
    int currentBar = 1;
    int totalBars = 4;

    bool operator==(const DiscordActivitySnapshot& o) const {
        return onWelcomeScreen == o.onWelcomeScreen
            && isPlaying == o.isPlaying
            && songTitle == o.songTitle
            && static_cast<int>(tempoBpm) == static_cast<int>(o.tempoBpm)
            && trackName == o.trackName
            && vstName == o.vstName
            && isDrums == o.isDrums
            && currentBar == o.currentBar
            && totalBars == o.totalBars;
    }
    bool operator!=(const DiscordActivitySnapshot& o) const { return !(*this == o); }
};

// Native zero-dependency Discord Desktop IPC Rich Presence client (Windows Named Pipes discord-ipc-0..9)
class DiscordPresenceManager {
public:
    enum class ConnectionState {
        Disabled,
        MissingAppId,
        WaitingForDiscord,
        Connected
    };

    DiscordPresenceManager();
    ~DiscordPresenceManager();

    void start();
    void stop();

    void applyConfig(const DiscordRpcConfig& cfg);
    void updateActivity(const DiscordActivitySnapshot& snapshot, bool forceImmediate = false);
    void requestReconnect();

    ConnectionState getConnectionState() const { return connState.load(std::memory_order_acquire); }
    bool isConnected() const { return getConnectionState() == ConnectionState::Connected; }
    juce::String getConnectedUser() const;
    juce::String getLastError() const;

private:
    void workerLoop();
    bool tryOpenAndHandshake(const juce::String& appId);
    void closePipe(bool sendClearFirst);
    bool writeFrame(uint32_t opcode, const std::string& utf8Json);
    bool readFrameWithTimeout(uint32_t& outOpcode, std::string& outPayload, int timeoutMs);
    void drainIncomingFrames();
    bool sendSetActivity(const DiscordRpcConfig& cfg, const DiscordActivitySnapshot& snap);

    void* pipeHandle = nullptr; // Win32 HANDLE (stored as void* to keep header clean of <windows.h>)
    int64_t sessionStartEpochSec = 0;

    std::atomic<bool> stopRequested { false };
    std::atomic<ConnectionState> connState { ConnectionState::MissingAppId };

    mutable std::mutex stateMutex;
    std::condition_variable wakeCv;
    DiscordRpcConfig currentConfig;
    DiscordActivitySnapshot latestSnapshot;
    bool configDirty = true;
    bool activityDirty = true;
    bool immediateActivityRequested = false;
    uint64_t activityGeneration = 1;
    bool reconnectRequested = false;

    juce::String connectedUsername;
    juce::String lastErrorText;
    juce::String activeAppIdOnPipe;

    std::thread workerThread;
};

} // namespace notate

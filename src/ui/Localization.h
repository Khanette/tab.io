#pragma once

#include <juce_core/juce_core.h>
#include <juce_data_structures/juce_data_structures.h>
#include <vector>

namespace notate {

enum class AppLanguage {
    English = 0,
    Turkish = 1
};

struct DiscordRpcConfig {
    static constexpr const char* kBuiltInAppId = "1578792484002336820";
    bool enabled = true;
    juce::String applicationId = kBuiltInAppId;
    juce::String largeImageKey = "tab_io_logo";
    bool showSongTitle = true;
    bool showTrackAndVst = true;
    bool showElapsedTime = true;
};

class AppSettings {
public:
    static AppSettings& instance() {
        static AppSettings s;
        return s;
    }

    AppLanguage getLanguage() const { return language; }
    bool isTurkish() const { return language == AppLanguage::Turkish; }

    void setLanguage(AppLanguage lang) {
        if (language != lang) {
            language = lang;
            save();
        }
    }

    const juce::StringArray& getRecentFiles() const { return recentFiles; }

    void addRecentFile(const juce::File& file) {
        auto path = file.getFullPathName().trim();
        if (path.isEmpty()) return;
        for (int i = recentFiles.size() - 1; i >= 0; --i) {
            if (recentFiles[i].equalsIgnoreCase(path))
                recentFiles.remove(i);
        }
        recentFiles.insert(0, path);
        while (recentFiles.size() > 12)
            recentFiles.remove(recentFiles.size() - 1);
        save();
    }

    void removeRecentFile(const juce::File& file) {
        auto path = file.getFullPathName().trim();
        bool changed = false;
        for (int i = recentFiles.size() - 1; i >= 0; --i) {
            if (recentFiles[i].equalsIgnoreCase(path)) {
                recentFiles.remove(i);
                changed = true;
            }
        }
        if (changed) save();
    }

    void clearRecentFiles() {
        if (!recentFiles.isEmpty()) {
            recentFiles.clear();
            save();
        }
    }

    const DiscordRpcConfig& getDiscordConfig() const { return discordConfig; }

    void setDiscordConfig(const DiscordRpcConfig& cfg) {
        discordConfig = cfg;
        save();
    }

private:
    AppSettings() { load(); }

    static juce::File getSettingsFile() {
        auto dir = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("tab.io");
        if (!dir.exists())
            dir.createDirectory();
        return dir.getChildFile("settings.json");
    }

    void load() {
        language = AppLanguage::English; // Default language is English
        recentFiles.clear();

        auto f = getSettingsFile();
        if (!f.existsAsFile()) return;

        auto parsed = juce::JSON::parse(f.loadFileAsString());
        if (auto* obj = parsed.getDynamicObject()) {
            auto langStr = obj->getProperty("language").toString().trim().toLowerCase();
            if (langStr == "tr" || langStr == "turkish")
                language = AppLanguage::Turkish;
            else
                language = AppLanguage::English;

            if (auto* arr = obj->getProperty("recentFiles").getArray()) {
                for (const auto& v : *arr) {
                    auto p = v.toString().trim();
                    if (p.isNotEmpty() && !recentFiles.contains(p, true))
                        recentFiles.add(p);
                }
            }

            if (obj->hasProperty("discordEnabled"))
                discordConfig.enabled = static_cast<bool>(obj->getProperty("discordEnabled"));
            // Always use the built-in official tab.io Application ID
            discordConfig.applicationId = DiscordRpcConfig::kBuiltInAppId;
            if (obj->hasProperty("discordLargeImageKey")) {
                auto key = obj->getProperty("discordLargeImageKey").toString().trim();
                if (key.isNotEmpty()) discordConfig.largeImageKey = key;
            }
            if (obj->hasProperty("discordShowSongTitle"))
                discordConfig.showSongTitle = static_cast<bool>(obj->getProperty("discordShowSongTitle"));
            if (obj->hasProperty("discordShowTrackAndVst"))
                discordConfig.showTrackAndVst = static_cast<bool>(obj->getProperty("discordShowTrackAndVst"));
            if (obj->hasProperty("discordShowElapsedTime"))
                discordConfig.showElapsedTime = static_cast<bool>(obj->getProperty("discordShowElapsedTime"));
        }
    }

    void save() const {
        auto* obj = new juce::DynamicObject();
        obj->setProperty("language", language == AppLanguage::Turkish ? "tr" : "en");

        juce::Array<juce::var> arr;
        for (const auto& p : recentFiles)
            arr.add(p);
        obj->setProperty("recentFiles", arr);

        obj->setProperty("discordEnabled", discordConfig.enabled);
        obj->setProperty("discordAppId", discordConfig.applicationId);
        obj->setProperty("discordLargeImageKey", discordConfig.largeImageKey);
        obj->setProperty("discordShowSongTitle", discordConfig.showSongTitle);
        obj->setProperty("discordShowTrackAndVst", discordConfig.showTrackAndVst);
        obj->setProperty("discordShowElapsedTime", discordConfig.showElapsedTime);

        getSettingsFile().replaceWithText(juce::JSON::toString(juce::var(obj), false));
    }

    AppLanguage language = AppLanguage::English;
    juce::StringArray recentFiles;
    DiscordRpcConfig discordConfig;
};

namespace i18n {
    inline AppLanguage getLanguage() { return AppSettings::instance().getLanguage(); }
    inline bool isTurkish() { return AppSettings::instance().isTurkish(); }
    inline void setLanguage(AppLanguage lang) { AppSettings::instance().setLanguage(lang); }
    inline juce::String tr(const char* english, const char* turkishUtf8) {
        return juce::String::fromUTF8(isTurkish() ? turkishUtf8 : english);
    }
}

} // namespace notate

#pragma once

#include "SMBR/ILedPanel.hpp"
#include "SMBR/ISystemModule.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <future>
#include <memory>
#include <mutex>

class LedPanelService : public ILedPanel {
public:
    explicit LedPanelService(std::shared_ptr<ISystemModule> systemModule);

    std::future<bool> setIntensity(float intensity, int8_t channelNumber, Source source = Source::Api) override;
    std::future<bool> setIntensities(float i0, float i1, float i2, float i3, Source source = Source::Api) override;

    /**
     * @brief Blinks the requested color and restores the last LED command.
     */
    void identify(const std::array<float, 4> & color);

private:
    /**
     * @brief Returns an already resolved successful future.
     */
    static std::future<bool> readyTrue();

    /**
     * @brief Sends intensities directly to the control module and waits for result.
     */
    void sendHardwareAndWait(const std::array<float, 4> & values);

    /**
     * @brief Reads current hardware intensities when no command was recorded yet.
     */
    void seedLastIfUnknown();

    /**
     * @brief Runs the blink sequence.
     */
    void blink(const std::array<float, 4> & color);

    /**
     * @brief Applies the last known LED command and releases the identification gate.
     */
    void restoreAndFinish();

    void clearIdentifying();

    static void sleepFor(std::chrono::milliseconds duration);

private:
    std::shared_ptr<ISystemModule> systemModule_;

    mutable std::mutex mutex_;
    std::mutex writeMutex_;

    std::array<float, 4> last_{0.0f, 0.0f, 0.0f, 0.0f};
    bool lastKnown_ = false;
    bool identifying_ = false;
};

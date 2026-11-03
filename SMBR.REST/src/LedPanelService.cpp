#include "LedPanelService.hpp"

#include "SMBR/Exceptions.hpp"
#include "SMBR/Log.hpp"

#include <stdexcept>
#include <thread>

namespace {

struct BlinkStep {
    bool on;
    std::chrono::milliseconds duration;
};

constexpr int IdentificationRepeats = 3;

const std::array<BlinkStep, 4> IdentificationPattern = {{
    {true,  std::chrono::milliseconds(140)},
    {false, std::chrono::milliseconds(140)},
    {true,  std::chrono::milliseconds(140)},
    {false, std::chrono::milliseconds(650)},
}};

}

LedPanelService::LedPanelService(std::shared_ptr<ISystemModule> systemModule)
    : systemModule_(std::move(systemModule))
{}

std::future<bool> LedPanelService::readyTrue() {
    std::promise<bool> promise;
    promise.set_value(true);
    return promise.get_future();
}

std::future<bool> LedPanelService::setIntensity(float intensity, int8_t channelNumber, Source source) {
    if (channelNumber < 0 || channelNumber > 3) {
        throw ArgumentException("LED channel must be between 0 and 3");
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (identifying_ && source == Source::Api) {
        throw ConflictException("LED identification is in progress");
    }

    last_[static_cast<size_t>(channelNumber)] = intensity;
    lastKnown_ = true;

    if (identifying_) {
        return readyTrue();
    }

    std::lock_guard<std::mutex> writeLock(writeMutex_);
    return systemModule_->controlModule()->setIntensity(intensity, channelNumber);
}

std::future<bool> LedPanelService::setIntensities(float i0, float i1, float i2, float i3, Source source) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (identifying_ && source == Source::Api) {
        throw ConflictException("LED identification is in progress");
    }

    last_ = {i0, i1, i2, i3};
    lastKnown_ = true;

    if (identifying_) {
        return readyTrue();
    }

    std::lock_guard<std::mutex> writeLock(writeMutex_);
    return systemModule_->controlModule()->setIntensities(i0, i1, i2, i3);
}

void LedPanelService::identify(const std::array<float, 4> & color) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (identifying_) {
            throw ConflictException("LED identification is already running");
        }
        identifying_ = true;
    }

    LNOTICE("LED") << "LED identification started" << LE;

    try {
        seedLastIfUnknown();
        blink(color);
        restoreAndFinish();
        LNOTICE("LED") << "LED identification finished" << LE;
    } catch (...) {
        try {
            restoreAndFinish();
        } catch (...) {
            clearIdentifying();
        }
        LNOTICE("LED") << "LED identification failed" << LE;
        throw;
    }
}

void LedPanelService::sendHardwareAndWait(const std::array<float, 4> & values) {
    std::lock_guard<std::mutex> lock(writeMutex_);
    auto future = systemModule_->controlModule()->setIntensities(
        values[0], values[1], values[2], values[3]);

    if (!future.get()) {
        throw std::runtime_error("Failed to set LED panel intensity");
    }
}

void LedPanelService::seedLastIfUnknown() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (lastKnown_) {
            return;
        }
    }

    std::array<float, 4> current{0.0f, 0.0f, 0.0f, 0.0f};
    auto controlModule = systemModule_->controlModule();

    std::array<std::future<IControlModule::LedIntensityMeasurement>, 4> futures;
    for (int8_t channel = 0; channel < 4; channel++) {
        try {
            futures[static_cast<size_t>(channel)] = controlModule->getIntensity(channel);
        } catch (...) {

        }
    }

    for (size_t channel = 0; channel < futures.size(); channel++) {
        try {
            current[channel] = futures[channel].get().intensity;
        } catch (...) {

        }
    }

    std::lock_guard<std::mutex> lock(mutex_);
    if (!lastKnown_) {
        last_ = current;
        lastKnown_ = true;
    }
}

void LedPanelService::blink(const std::array<float, 4> & color) {
    const std::array<float, 4> off{0.0f, 0.0f, 0.0f, 0.0f};
    const size_t stepsPerRepeat = IdentificationPattern.size();
    const size_t totalSteps = IdentificationRepeats * stepsPerRepeat;

    for (size_t stepIndex = 0; stepIndex < totalSteps; stepIndex++) {
        const auto & step = IdentificationPattern[stepIndex % stepsPerRepeat];
        const bool isLastStep = (stepIndex + 1 == totalSteps);

        if (isLastStep && !step.on) {
            break;
        }

        sendHardwareAndWait(step.on ? color : off);
        sleepFor(step.duration);
    }
}

void LedPanelService::restoreAndFinish() {
    std::lock_guard<std::mutex> lock(mutex_);
    sendHardwareAndWait(last_);
    identifying_ = false;
}

void LedPanelService::clearIdentifying() {
    std::lock_guard<std::mutex> lock(mutex_);
    identifying_ = false;
}

void LedPanelService::sleepFor(std::chrono::milliseconds duration) {
    std::this_thread::sleep_for(duration);
}

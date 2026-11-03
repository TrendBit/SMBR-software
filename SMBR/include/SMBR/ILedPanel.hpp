#pragma once

#include <cstdint>
#include <future>
#include <memory>

/**
 * @class ILedPanel
 * @brief Shared entry point for writing LED panel intensities.
 */
class ILedPanel {
public:
    typedef std::shared_ptr<ILedPanel> Ptr;

    /**
     * @brief Origin of an LED command.
     */
    enum class Source {
        Api,
        Recipe
    };

    virtual ~ILedPanel() = default;

    /**
     * @brief Sets the intensity of a single LED channel.
     */
    virtual std::future<bool> setIntensity(float intensity, int8_t channelNumber, Source source = Source::Api) = 0;

    /**
     * @brief Sets the intensities of all four LED channels.
     */
    virtual std::future<bool> setIntensities(float i0, float i1, float i2, float i3, Source source = Source::Api) = 0;
};

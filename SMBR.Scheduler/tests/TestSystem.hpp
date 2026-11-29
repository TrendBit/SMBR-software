#pragma once

#include <SMBR/ISystemModule.hpp>
#include <SMBR/ReportChannels.hpp>
#include <SMBR/ILedPanel.hpp>
#include <array>
#include <mutex>
#include <stdexcept>
#include <utility>

// Script tests never contact hardware. Cleanup stops at the first control call.
class TestSystem final : public ISystemModule {
public:
    IReporting::Ptr reporting() override { return reporting_; }
    std::future<AvailableModules> getAvailableModules() override { throw std::runtime_error("No hardware in test"); }
    std::shared_ptr<ISensorModule> sensorModule() override { return {}; }
    std::shared_ptr<IControlModule> controlModule() override { throw std::runtime_error("No hardware in test"); }
    std::shared_ptr<ICoreModule> coreModule() override { return {}; }
    std::shared_ptr<IPumpsModule> pumpsModule(Instance) override { return {}; }
    std::shared_ptr<IModuleIssues> issues() override { return {}; }
    std::shared_ptr<ICommonModule> commonModule(ModuleID) override { return {}; }
    std::set<ModuleID> existing() override { return {}; }
private:
    IReporting::Ptr reporting_ = std::make_shared<ReportChannels>();
};

class TestLedPanel final : public ILedPanel {
public:
    std::future<bool> setIntensity(float intensity, int8_t, Source source) override {
        return setIntensities(intensity, 0, 0, 0, source);
    }
    std::future<bool> setIntensities(float a, float b, float c, float d, Source source) override {
        std::lock_guard<std::mutex> lock(mutex);
        if (source != Source::Recipe) throw std::runtime_error("Expected recipe LED write");
        writes.push_back({a, b, c, d});
        std::promise<bool> result;
        result.set_value(true);
        return result.get_future();
    }
    std::vector<std::array<float, 4>> snapshot() const {
        std::lock_guard<std::mutex> lock(mutex);
        return writes;
    }
private:
    mutable std::mutex mutex;
    std::vector<std::array<float, 4>> writes;
};

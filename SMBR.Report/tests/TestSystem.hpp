#pragma once
#include <SMBR/ISystemModule.hpp>
#include <SMBR/ReportChannels.hpp>
#include <stdexcept>
#include <utility>

class TestSystem final : public ISystemModule {
public:
    explicit TestSystem(std::vector<IReportChannel::Ptr> channels) {
        for (size_t i = 0; i < channels.size(); ++i)
            reporting_->registerReportChannel(std::to_string(i), std::move(channels[i]));
    }
    IReporting::Ptr reporting() override { return reporting_; }
    std::future<AvailableModules> getAvailableModules() override { throw std::runtime_error("No hardware in test"); }
    std::shared_ptr<ISensorModule> sensorModule() override { return {}; }
    std::shared_ptr<IControlModule> controlModule() override { return {}; }
    std::shared_ptr<ICoreModule> coreModule() override { return {}; }
    std::shared_ptr<IPumpsModule> pumpsModule(Instance) override { return {}; }
    std::shared_ptr<IModuleIssues> issues() override { return {}; }
    std::shared_ptr<ICommonModule> commonModule(ModuleID) override { return {}; }
    std::set<ModuleID> existing() override { return {}; }
private:
    IReporting::Ptr reporting_ = std::make_shared<ReportChannels>();
};

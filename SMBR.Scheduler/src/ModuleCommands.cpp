#include "ModuleCommands.hpp"

#include <SMBR/Exceptions.hpp>
#include <SMBR/Interpreter.hpp>
#include <SMBR/Script.hpp>
#include <SMBR/Parser.hpp>

#include <fstream>

void registerModuleBlocks(CommandFactory & f){

    {
        CommandInfo info(
            "illumination",
            {
                {"i0", "Intensity of channel 0"},
                {"i1", "Intensity of channel 1"},
                {"i2", "Intensity of channel 2"},
                {"i3", "Intensity of channel 3"},
            },
            "Illumination command"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::IlluminationCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "temperature",
            {
                {"temperature", "Target temperature"},
            },
            "Heating/Cooling command"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::HeaterCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "heater_off",
            {
            },
            "Disables Heating/Cooling"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::HeaterOffCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "mix",
            {
                {"time", "Time to mix"},
                {"rpm" , "Rotation per minute of mixer"},
            },
            "Mixing command"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::MixerCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "pump",
            {
                {"volume", "Volume of pumped liquid in ml"},
                {"flowrate", "Flowrate of pumping in ml/min"},
            },
            "Pump command"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::PumpCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "air",
            {
                {"volume", "Volume of air in ml"},
                {"flowrate", "Flowrate of pumping in ml/min"},
            },
            "Aerator command"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::AeratorCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "display",
            {
                {"message", "Message to display", true},
            },
            "Display text on the OLED, expanding declared $name arguments."
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::DisplayCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "measure_ojip",
            {
                {"length", "Length of measurement in ms", true},
                {"samples", "Number of samples to capture", true},
                {"gain", "Signal amplifier gain (1,10,50)", true},
            },
            "Capture OJIP data from fluorometer, does not export them"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::FluorometerCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "fluorometer_calibrate",
            {
            },
            "Starts fluorometer calibration, which can take around 4 seconds"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::FluorometerCalibrateCommand>(block, ctx);
        });
    }

    {
        CommandInfo info(
            "spectrophotometer_calibrate",
            {
            },
            "Starts spectrophotometer calibration, which can take around 2 seconds"
        );
        f.registerCommand(info, [](Block::Ptr block, ParseContext::Ptr ctx) {
            return std::make_shared<Scripting::SpectrophotometerCalibrateCommand>(block, ctx);
        });
    }
}

#pragma once

#include "../core/sunmao_engine.h"

#include <fcitx-config/configuration.h>
#include <fcitx-config/enum.h>
#include <fcitx-config/iniparser.h>
#include <fcitx-utils/i18n.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputcontextproperty.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/instance.h>

#include <memory>
#include <string>

namespace sunmao {

FCITX_CONFIG_ENUM(PinyinSchemeOption, FullPinyin, Ziranma, Flypy, MSPY, Sogou);

FCITX_CONFIGURATION(
    SunmaoConfig,
    fcitx::Option<PinyinSchemeOption> scheme{
        this, "Scheme", _("拼音方案"), PinyinSchemeOption::FullPinyin};
    fcitx::Option<int, fcitx::IntConstrain> beamWidth{
        this, "BeamWidth", _("GPT-2 Beam 宽度"), 16, fcitx::IntConstrain(4, 32)};
    fcitx::Option<int, fcitx::IntConstrain> threads{
        this, "Threads", _("CPU 推理线程数"), 4, fcitx::IntConstrain(1, 16)};
    fcitx::Option<bool> repick{
        this, "Repick", _("允许 GPT-2 自动改写低置信度首选"), true};
    fcitx::Option<bool> deDisambig{
        this, "DeDisambig", _("自动分辨 的/地/得"), true};
    fcitx::Option<bool> markUncertain{
        this, "MarkUncertain", _("标记低置信度词块"), true};
    fcitx::Option<std::string> modelDir{
        this, "ModelDir", _("模型目录 (留空则自动查找)"), ""};);

class SunmaoFcitx5Engine : public fcitx::InputMethodEngineV2 {
public:
    explicit SunmaoFcitx5Engine(fcitx::Instance* instance);
    ~SunmaoFcitx5Engine() override;

    void activate(const fcitx::InputMethodEntry& entry,
                  fcitx::InputContextEvent& event) override;
    void deactivate(const fcitx::InputMethodEntry& entry,
                    fcitx::InputContextEvent& event) override;
    std::vector<fcitx::InputMethodEntry> listInputMethods() override;
    void keyEvent(const fcitx::InputMethodEntry& entry,
                  fcitx::KeyEvent& keyEvent) override;
    void reset(const fcitx::InputMethodEntry& entry,
               fcitx::InputContextEvent& event) override;

    const fcitx::Configuration* getConfig() const override { return &config_; }
    void setConfig(const fcitx::RawConfig& config) override;

    std::string subModeLabelImpl(const fcitx::InputMethodEntry&,
                                 fcitx::InputContext&) override;

    SunmaoEngine& core() { return engine_; }
    const SunmaoConfig& config() const { return config_; }
    void updateUI(fcitx::InputContext* ic, bool showModeToast = false);

private:
    void reloadConfig();
    void syncEngineConfig();
    void maybeReloadControlSettings();

    fcitx::Instance* instance_;
    SunmaoConfig config_;
    SunmaoEngine engine_;
    bool shiftOnly_ = false;
    bool doubleQuoteOpen_ = true;
    bool singleQuoteOpen_ = true;
    int selectedCandidate_ = 0;
    bool expanded_ = false;
    int page_ = 0;
    int uiSock_ = -1;
    std::string uiSockPath_;
    std::string settingsPath_;
    long long settingsMtime_ = 0;
};

class SunmaoEngineFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* manager) override {
        return new SunmaoFcitx5Engine(manager->instance());
    }
};

}  // namespace sunmao

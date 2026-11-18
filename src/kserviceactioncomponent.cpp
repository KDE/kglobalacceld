/*
    SPDX-FileCopyrightText: 2008 Michael Jansen <kde@michael-jansen.biz>
    SPDX-FileCopyrightText: 2016 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2021 David Redondo <kde@david-redondo.de>

    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "kserviceactioncomponent.h"

#include "globalshortcutcontext.h"
#include "kglobalshortcuttrigger.h"
#include "logging.h"

#include <QFileInfo>

#include <KIO/ApplicationLauncherJob>
#include <KIO/UntrustedProgramHandlerInterface>
#include <KNotificationJobUiDelegate>

using namespace Qt::StringLiterals;

static constexpr QLatin1StringView PassThroughKeyEventConfigKey = "PassThroughKeyEvent"_L1;
static constexpr QLatin1StringView CurrentTriggerSuffix = "|Current"_L1;

class UntrustedProgramHandler : public KIO::UntrustedProgramHandlerInterface
{
public:
    UntrustedProgramHandler(QObject *parent)
        : KIO::UntrustedProgramHandlerInterface(parent)
    {
    }

    void showUntrustedProgramWarning(KJob * /*job*/, const QString & /*programName*/) override
    {
        Q_EMIT result(true);
    }
};

QString makeUniqueName(const KService::Ptr &service)
{
    if (service->storageId().startsWith(QLatin1Char('/'))) {
        return QFileInfo(service->storageId()).fileName();
    }

    return service->storageId();
}

KServiceActionComponent::KServiceActionComponent(KService::Ptr service, GlobalShortcutsRegistry *registry)
    : Component(makeUniqueName(service), service->name(), registry)
    , m_service(service)
{
}

KServiceActionComponent::~KServiceActionComponent() = default;

void KServiceActionComponent::emitGlobalShortcutEvent(const GlobalShortcut &shortcut, ShortcutKeyState state, const QString &activationToken)
{
    if (state != ShortcutKeyState::Pressed) {
        return;
    }

    KIO::ApplicationLauncherJob *job = nullptr;

    if (shortcut.uniqueName() == QLatin1String("_launch")) {
        job = new KIO::ApplicationLauncherJob(m_service);
    } else {
        const auto actions = m_service->actions();
        const auto it = std::find_if(actions.cbegin(), actions.cend(), [&shortcut](const KServiceAction &action) {
            return action.name() == shortcut.uniqueName();
        });
        if (it == actions.cend()) {
            qCCritical(KGLOBALACCELD, "failed to find an action matching the '%s' name", qPrintable(shortcut.uniqueName()));
            return;
        } else {
            job = new KIO::ApplicationLauncherJob(*it);
        }
    }

    auto *delegate = new KNotificationJobUiDelegate(KJobUiDelegate::AutoHandlingEnabled);
    // ApplicationLauncherJob refuses to launch desktop files in /usr/share/kglobalaccel/ unless they are marked as executable
    // to avoid that add our own UntrustedProgramHandler that accepts the launch regardless
    new UntrustedProgramHandler(delegate);
    job->setUiDelegate(delegate);
    job->setStartupId(activationToken.toUtf8());
    job->start();
}

bool KServiceActionComponent::cleanUp()
{
    qCDebug(KGLOBALACCELD) << "Disabling desktop file";

    const auto shortcuts = allShortcuts();
    for (GlobalShortcut *shortcut : shortcuts) {
        shortcut->setIsPresent(false);
    }

    return Component::cleanUp();
}

void KServiceActionComponent::writeSettings(KConfigGroup &config, KConfigGroup &state) const
{
    // Clear the config so we remove entries after forgetGlobalShortcut
    config.deleteGroup();
    state.deleteGroup();

    // Now write all contexts
    for (GlobalShortcutContext *context : std::as_const(_contexts)) {
        KConfigGroup contextGroup;
        KConfigGroup contextStateGroup;

        if (context->uniqueName() == QLatin1String("default")) {
            contextGroup = config;
            contextStateGroup = state;
        } else {
            contextGroup = KConfigGroup(&config, context->uniqueName());
            contextStateGroup = KConfigGroup(&state, context->uniqueName());
        }

        KConfigGroup keysExtraInfoGroup(&contextGroup, "$Keys"_L1);
        KConfigGroup triggersGroup(&contextGroup, "$Triggers"_L1);
        QStringList triggerParamStrings;

        for (const GlobalShortcut *shortcut : std::as_const(context->_actionsMap)) {
            // We do not write fresh shortcuts.
            // We do not write session shortcuts
            if (shortcut->isFresh() || shortcut->isSessionShortcut()) {
                continue;
            }

            if (shortcut->keys() != shortcut->defaultKeys()) {
                contextGroup.writeEntry(shortcut->uniqueName(), stringFromKeys(shortcut->keys()));
            } else {
                contextGroup.revertToDefault(shortcut->uniqueName());
            }

            KConfigGroup currentKeysExtraInfoGroup(&keysExtraInfoGroup, shortcut->uniqueName());

            if (currentKeysExtraInfoGroup.readEntry(PassThroughKeyEventConfigKey, false) == shortcut->shouldPassThroughKeyEvent()) {
                currentKeysExtraInfoGroup.revertToDefault(PassThroughKeyEventConfigKey);
            } else {
                currentKeysExtraInfoGroup.writeEntry(PassThroughKeyEventConfigKey, shortcut->shouldPassThroughKeyEvent());
            }

            contextStateGroup.writeEntry(shortcut->uniqueName(), shortcut->serial());

            KConfigGroup actionTriggersGroup(&triggersGroup, shortcut->uniqueName());
            const auto triggerTypes = shortcut->triggerTypes();

            for (const QString &triggerType : triggerTypes) {
                const auto defaultTriggers = shortcut->defaultTriggers(triggerType);

                if (shortcut->hasOverrideTriggerAssignments(triggerType)) {
                    triggerParamStrings.clear();
                    const auto triggers = shortcut->triggers(triggerType);
                    for (const KGlobalShortcutTrigger &trigger : triggers) {
                        triggerParamStrings.append(trigger.paramString());
                    }
                    actionTriggersGroup.writeEntry(triggerType + CurrentTriggerSuffix, triggerParamStrings);
                }
            }
        }
    }
}

void KServiceActionComponent::loadSettings(const KConfigGroup &configGroup, const KConfigGroup &stateGroup)
{
    // Action shortcuts
    const auto actions = m_service->actions();
    for (const KServiceAction &action : actions) {
        const QString defaultShortcutString = action.property<QString>(QStringLiteral("X-KDE-Shortcuts")).replace(QLatin1Char(','), QLatin1Char('\t'));
        const QString shortcutString = configGroup.readEntry(action.name(), defaultShortcutString);
        const quint64 serial = stateGroup.readEntry<uint64_t>(action.name(), 0);

        GlobalShortcut *shortcut = registerShortcut(action.name(), action.text(), shortcutString, defaultShortcutString, serial);

        const KConfigGroup keysExtraInfoGroup(&configGroup, "$Keys"_L1);
        const KConfigGroup currentKeysExtraInfoGroup(&keysExtraInfoGroup, action.name());

        shortcut->setPassThroughKeyEvent(currentKeysExtraInfoGroup.readEntry(PassThroughKeyEventConfigKey, false));
        shortcut->setIsPresent(true);
    }

    // Inverse actions - load only after all actions are registered, so they can be properly paired
    for (const KServiceAction &action : actions) {
        const QStringList entry = action.property<QStringList>(QStringLiteral("X-KDE-InverseAction"));
        if (!entry.isEmpty()) {
            loadInverseAction(action.name(), entry);
        }
    }

    const QString type = m_service->property<QString>(QStringLiteral("X-KDE-GlobalShortcutType"));

    // Type can be Application or Service
    // For applications add a lauch shortcut
    // If no type is set assume Application
    if (type.isEmpty() || type == QLatin1String("Application")) {
        const QString defaultShortcutString = m_service->property<QString>(QStringLiteral("X-KDE-Shortcuts")).replace(QLatin1Char(','), QLatin1Char('\t'));
        const QString shortcutString = configGroup.readEntry("_launch", defaultShortcutString);
        const quint64 serial = stateGroup.readEntry<uint64_t>("_launch", 0);
        GlobalShortcut *shortcut = registerShortcut(QStringLiteral("_launch"), m_service->name(), shortcutString, defaultShortcutString, serial);
        shortcut->setIsPresent(true);
    }

    // Default triggers could be loaded here, but applications and services should not define
    // their own gestures. That's the responsibility of the KGlobalAccelD host (e.g. KWin), which
    // would call KGlobalAccelD::setDefaultShortcutTriggers() privately.
}

#include "moc_kserviceactioncomponent.cpp"

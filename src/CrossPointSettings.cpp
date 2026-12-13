#include "CrossPointSettings.h"

#include <BlePageTurnerJson.h>
#include <I18n.h>
#include <Logging.h>
#include <ObfuscationUtils.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <limits>
#include <string>

#include "I18nKeys.h"
#include "ReaderFontSizes.h"
#include "ReaderLineSpacing.h"
#include "SettingsList.h"
#include "fontIds.h"
#include "util/ParagraphIndentMigration.h"
#include "util/PluginLocations.h"

namespace {

// Stack buffer for "<key>_obf" key construction — avoids a std::string
// allocation per obfuscated setting on every save and load.
constexpr size_t OBF_KEY_BUF = 64;

// Null-terminated copy into a fixed-size settings field.
void copyToField(char* dest, const char* src, const size_t maxLen) {
  strncpy(dest, src, maxLen - 1);
  dest[maxLen - 1] = '\0';
}

}  // namespace

void CrossPointSettings::validateFrontButtonMapping(CrossPointSettings& settings) {
  const uint8_t mapping[] = {settings.frontButtonBack, settings.frontButtonConfirm, settings.frontButtonLeft,
                             settings.frontButtonRight};
  for (size_t i = 0; i < 4; i++) {
    for (size_t j = i + 1; j < 4; j++) {
      if (mapping[i] == mapping[j]) {
        settings.frontButtonBack = FRONT_HW_BACK;
        settings.frontButtonConfirm = FRONT_HW_CONFIRM;
        settings.frontButtonLeft = FRONT_HW_LEFT;
        settings.frontButtonRight = FRONT_HW_RIGHT;
        return;
      }
    }
  }
}

uint8_t CrossPointSettings::sleepTimeoutEnumToMinutes(const uint8_t legacyValue) {
  switch (legacyValue) {
    case SLEEP_1_MIN:
      return 1;
    case SLEEP_5_MIN:
      return 5;
    case SLEEP_15_MIN:
      return 15;
    case SLEEP_30_MIN:
      return 30;
    case SLEEP_10_MIN:
    default:
      return 10;
  }
}

void CrossPointSettings::toJson(JsonDocument& doc) const {
  const CrossPointSettings& s = *this;

  auto visit = [&](const SettingInfo& info) {
    if (!info.key) return;
    // Dynamic entries (KOReader etc.) are stored in their own files — skip.
    if (!info.valuePtr && !info.stringOffset) return;

    if (info.stringOffset) {
      const char* strPtr = (const char*)&s + info.stringOffset;
      if (info.obfuscated) {
        char obfKey[OBF_KEY_BUF];
        snprintf(obfKey, sizeof(obfKey), "%s_obf", info.key);
        doc[obfKey] = obfuscation::obfuscateToBase64(strPtr);
      } else {
        doc[info.key] = strPtr;
      }
    } else {
      doc[info.key] = s.*(info.valuePtr);
    }
  };
  forEachBaseSetting(visit);

  // Front button remap — managed by RemapFrontButtons sub-activity, not in SettingsList.
  doc["frontButtonBack"] = frontButtonBack;
  doc["frontButtonConfirm"] = frontButtonConfirm;
  doc["frontButtonLeft"] = frontButtonLeft;
  doc["frontButtonRight"] = frontButtonRight;
  // Font family and size — both use dynamic getter/setters in SettingsList (the
  // option lists depend on the SD font registry), so the generic loop skips them.
  doc["fontFamily"] = STORED_NOTOSANS;
  doc["fontSize"] = fontPointSize;
  // SD card font family name — not in SettingsList, save manually
  if (sdFontFamilyName[0] != '\0') {
    doc["sdFontFamilyName"] = sdFontFamilyName;
  }
  doc["myStyleValid"] = myStyleValid;
  doc["myStylePoint"] = myStylePoint;
  doc["myStyleSpacing"] = myStyleSpacing;
  doc["myStyleMargin"] = myStyleMargin;
  doc["myStyleFont"] = myStyleFont;
  doc["nightLightEnabled"] = nightLightEnabled;
  doc["nightLightFrom"] = nightLightFrom;
  doc["nightLightUntil"] = nightLightUntil;
  doc["nightLightWarmth"] = nightLightWarmth;
  // Dictionary folder name — uses dynamic getter/setter in SettingsList, save manually
  if (userName[0] != '\0') {
    doc["userName"] = userName;
  }
  doc["wallpaperMode"] = wallpaperMode;
  doc["wallpaperRotate"] = wallpaperRotate;
  doc["wallpaperLast"] = wallpaperLast;
  doc["elementxWallpaperMigrated"] = elementxWallpaperMigrated;
  if (dictionaryName[0] != '\0') {
    doc["dictionaryName"] = dictionaryName;
  }
  // ElementX button-map migration flag — not in SettingsList, save manually.
  doc["elementxButtonMapMigrated"] = elementxButtonMapMigrated;
  // ElementX touch-gesture migration flag — not in SettingsList, save manually.
  doc["elementxTouchGestureMigrated"] = elementxTouchGestureMigrated;
  // ElementX center double-tap migration flag — not in SettingsList, save manually.
  doc["elementxHomeDoubleTapMigrated"] = elementxHomeDoubleTapMigrated;
  doc["elementxTouchShortcutRemoved"] = elementxTouchShortcutRemoved;
  // The displayed option list varies by board, so this setting uses a dynamic
  // display-index mapping and is skipped by the generic persistence loop.
  doc["longPressMenuFunction"] = longPressMenuFunction;
  doc["shortPwrBtn"] = shortPwrBtn;
  // ElementX: minimal reader footer migration marker — handled manually.
  doc["elementxFooterMigrated"] = elementxFooterMigrated;
  doc["elementxMenuMigrated"] = elementxMenuMigrated;
  doc["elementxThemeMigrated"] = elementxThemeMigrated;
  doc["lockPinEnabled"] = lockPinEnabled;
  doc["lockPinSalt"] = lockPinSalt;
  doc["lockPinHash"] = lockPinHash;

  // Language -- managed by LanguageSelectActivity, not in SettingsList.
  // Stored as ISO code string ("EN", "DE", ...) for stability across enum reorders.
  doc["language"] = (language < getLanguageCount()) ? LANGUAGE_CODES[language] : "EN";

  // A uint16_t mask, so it does not fit the uint8_t generic loop. Omitted while
  // unconfigured, so the default keeps following the UI language.
  if (keyboardLayouts != 0) {
    doc["keyboardLayouts"] = keyboardLayouts;
  }

  bleturner::writeJson(ble, doc);
}

bool CrossPointSettings::fromJson(JsonVariantConst doc) {
  CrossPointSettings& s = *this;
  bool needsResave = false;

  auto clamp = [](uint8_t val, uint8_t maxVal, uint8_t def) -> uint8_t { return val < maxVal ? val : def; };

  auto visit = [&](const SettingInfo& info) {
    if (!info.key) return;
    // Dynamic entries (KOReader etc.) are stored in their own files — skip.
    if (!info.valuePtr && !info.stringOffset) return;

    if (info.stringOffset) {
      // destPtr starts out holding the struct-initializer default; it stays that
      // way unless the document actually carries a value for this key.
      char* destPtr = (char*)&s + info.stringOffset;
      if (info.stringMaxLen == 0) {
        LOG_ERR("CPS", "Misconfigured SettingInfo: stringMaxLen is 0 for key '%s'", info.key);
        destPtr[0] = '\0';
        needsResave = true;
        return;
      }

      bool loaded = false;
      if (info.obfuscated) {
        char obfKey[OBF_KEY_BUF];
        snprintf(obfKey, sizeof(obfKey), "%s_obf", info.key);
        bool ok = false;
        bool tooLong = false;
        const std::string decoded =
            obfuscation::deobfuscateFromBase64(doc[obfKey] | "", info.stringMaxLen - 1, &ok, &tooLong);
        if (tooLong) {
          LOG_ERR("CPS", "Oversized obfuscated value for key '%s'", info.key);
          needsResave = true;
        }
        if (ok && !decoded.empty()) {
          copyToField(destPtr, decoded.c_str(), info.stringMaxLen);
          loaded = true;
        }
      }
      if (!loaded) {
        // Read as const char*, never `| std::string(...)`: ArduinoJson's
        // std::string converter drags a per-TU copy of the serializer into
        // flash. See the note in PersistableStore.h.
        const char* raw = doc[info.key].is<const char*>() ? doc[info.key].as<const char*>() : nullptr;
        if (raw) {
          // Obfuscated field recovered from a legacy plaintext value -> resave.
          if (info.obfuscated && strcmp(raw, destPtr) != 0) needsResave = true;
          copyToField(destPtr, raw, info.stringMaxLen);
        }
      }
    } else {
      const uint8_t fieldDefault = s.*(info.valuePtr);  // struct-initializer default, read before we overwrite it
      uint8_t v = doc[info.key] | fieldDefault;
      if (info.type == SettingType::ENUM) {
        v = clamp(v, (uint8_t)info.enumLabels().size(), fieldDefault);
      } else if (info.type == SettingType::TOGGLE) {
        v = clamp(v, (uint8_t)2, fieldDefault);
      } else if (info.type == SettingType::VALUE) {
        if (v < info.valueRange.min)
          v = info.valueRange.min;
        else if (v > info.valueRange.max)
          v = info.valueRange.max;
      }
      s.*(info.valuePtr) = v;
    }
  };
  forEachBaseSetting(visit);

  // Lock PIN: any malformed value falls back to disabled/empty (fails open).
  lockPinEnabled = (doc["lockPinEnabled"] | 0) == 1 ? 1 : 0;
  lockPinSalt[0] = '\0';
  lockPinHash[0] = '\0';
  if (doc["lockPinSalt"].is<const char*>()) copyToField(lockPinSalt, doc["lockPinSalt"].as<const char*>(), sizeof(lockPinSalt));
  if (doc["lockPinHash"].is<const char*>()) copyToField(lockPinHash, doc["lockPinHash"].as<const char*>(), sizeof(lockPinHash));

  // Plugin System did not exist in older settings files. Preserve the behavior
  // of users who already have SD plugins installed, while keeping the new
  // default disabled on clean installs.
  if (doc["pluginsEnabled"].isNull()) {
    pluginsEnabled = PluginLocations::anyPluginInstalledOnDisk() ? 1 : 0;
    needsResave = true;
  }

  // ElementX button map: stock 2.0.0 files predate the map keys, so a file
  // that still carries sideButtonLayout but no map key is a stock file. Adopt
  // the user's existing choices once: the side layout picks the tap
  // directions and the old long-press behavior picks the hold actions. Fresh
  // installs never reach this (no file, so the struct defaults — Wellington's
  // layout — stand), and a file that already has map keys keeps them. The
  // marker is persisted manually (see toJson).
  elementxButtonMapMigrated = doc["elementxButtonMapMigrated"] | (uint8_t)0;
  if (!elementxButtonMapMigrated) {
    if (doc["sideLeftTapAction"].isNull() && !doc["sideButtonLayout"].isNull()) {
      bool sideButtonsDisabled = false;
      switch (sideButtonLayout) {
        case PREV_NEXT:
          sideLeftTapAction = static_cast<uint8_t>(HomeButtonAction::PreviousPage);
          sideRightTapAction = static_cast<uint8_t>(HomeButtonAction::NextPage);
          break;
        case NEXT_PREV:
          // Already the ElementX factory default; kept explicit for clarity.
          sideLeftTapAction = static_cast<uint8_t>(HomeButtonAction::NextPage);
          sideRightTapAction = static_cast<uint8_t>(HomeButtonAction::PreviousPage);
          break;
        case NEXT_NEXT:
          sideLeftTapAction = static_cast<uint8_t>(HomeButtonAction::NextPage);
          sideRightTapAction = static_cast<uint8_t>(HomeButtonAction::NextPage);
          break;
        case PREV_PREV:
          sideLeftTapAction = static_cast<uint8_t>(HomeButtonAction::PreviousPage);
          sideRightTapAction = static_cast<uint8_t>(HomeButtonAction::PreviousPage);
          break;
        case SIDE_BUTTONS_DISABLED:
        default:
          // Stock disabled means fully inert: taps, holds, and the chord
          // alike, so the hold mapping below must not re-arm them (e.g. to
          // font size) and the chord must not stay on its struct default.
          sideLeftTapAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
          sideRightTapAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
          sideLeftHoldAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
          sideRightHoldAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
          sideChordAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
          sideButtonsDisabled = true;
          break;
      }
      if (!sideButtonsDisabled) {
        if (longPressButtonBehavior == CHAPTER_SKIP) {
          sideLeftHoldAction = static_cast<uint8_t>(HomeButtonAction::SkipChapter);
          sideRightHoldAction = static_cast<uint8_t>(HomeButtonAction::SkipChapter);
        } else if (longPressButtonBehavior == ORIENTATION_CHANGE) {
          // Rotation on button hold is not part of the ElementX map; the user
          // still rotates from the text menu or Settings.
          sideLeftHoldAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
          sideRightHoldAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
        }
        // OFF keeps the struct defaults: hold changes the font size.
      }
      needsResave = true;
    }
    elementxButtonMapMigrated = 1;
    needsResave = true;
  }

  const auto indentSpaces = doc["paragraphIndentSpaces"];
  const bool hasSavedWidth = indentSpaces.is<int>();
  const int savedWidth = hasSavedWidth ? indentSpaces.as<int>() : 0;
  paragraphIndentSpaces = migrateParagraphIndentSpaces(hasSavedWidth, savedWidth, extraParagraphSpacing != 0);
  if (!hasSavedWidth || savedWidth < 0 || savedWidth > 5) needsResave = true;

  // Older files stored one combined touch mode under "touchReaderControls":
  // 0=off, 1=tap, 2=swipe, 3=inverted tap. Split it into the master toggle
  // plus the per-direction gesture pair (the generic loop above already folded
  // out-of-range toggle values back to the On default).
  if (doc["pageTurnGesture"].isNull() && doc["previousPageGesture"].isNull() &&
      doc["touchReaderControls"].is<uint8_t>()) {
    const uint8_t mode = doc["touchReaderControls"].as<uint8_t>();
    if (mode >= 1 && mode <= 3) {
      touchReaderControls = TOUCH_READER_ON;
      pageTurnGesture = mode == 1 ? TAP_ONLY : mode == 2 ? SWIPE_ONLY : INVERTED_TAP;
      previousPageGesture = pageTurnGesture;
      needsResave = true;
    }
  }

  // ElementX touch gestures: stock 2.0.0 defaults both directions to
  // SWIPE_ONLY, so side taps never turned pages. Adopt TAP_AND_SWIPE once,
  // when the file still carries the untouched stock pair; any other saved
  // value marks the gestures as user-chosen and is preserved. A file with
  // only one gesture key cannot come from a stock or UI save (both keys are
  // always written together), so a lone SWIPE_ONLY is stock residue too and
  // adopts the new default, while any other lone value is preserved and the
  // missing direction already picked up the new struct default. Files without
  // the keys already picked up the new struct defaults in the generic loop
  // above (or the legacy combined-mode split just before this), so they need
  // no change. The marker is persisted manually (see toJson).
  elementxTouchGestureMigrated = doc["elementxTouchGestureMigrated"] | (uint8_t)0;
  if (!elementxTouchGestureMigrated) {
    const bool hasNextGesture = !doc["pageTurnGesture"].isNull();
    const bool hasPreviousGesture = !doc["previousPageGesture"].isNull();
    if (hasNextGesture && hasPreviousGesture) {
      if (pageTurnGesture == SWIPE_ONLY && previousPageGesture == SWIPE_ONLY) {
        pageTurnGesture = TAP_AND_SWIPE;
        previousPageGesture = TAP_AND_SWIPE;
        needsResave = true;
      }
    } else if (hasNextGesture && pageTurnGesture == SWIPE_ONLY) {
      // Lone stock residue: the missing direction already defaults to
      // TAP_AND_SWIPE, so only this one needs adopting.
      pageTurnGesture = TAP_AND_SWIPE;
      needsResave = true;
    } else if (hasPreviousGesture && previousPageGesture == SWIPE_ONLY) {
      previousPageGesture = TAP_AND_SWIPE;
      needsResave = true;
    }
    elementxTouchGestureMigrated = 1;
    needsResave = true;
  }

  if (doc["sleepTimeoutMinutes"].isNull() && !doc["sleepTimeout"].isNull()) {
    const uint8_t legacyValue =
        clamp(doc["sleepTimeout"] | (uint8_t)SLEEP_10_MIN, SLEEP_TIMEOUT_COUNT, (uint8_t)SLEEP_10_MIN);
    sleepTimeoutMinutes = sleepTimeoutEnumToMinutes(legacyValue);
    needsResave = true;
  }
  // "lineSpacing" saves predate the 1.0 option: Tight/Normal/Wide/Extra Wide (0..3) become 1.1..1.45.
  if (doc["lineHeight"].isNull() && doc["lineSpacing"].is<uint8_t>()) {
    const int legacyValue = doc["lineSpacing"].as<uint8_t>();
    lineSpacing = legacyValue + 1 < LINE_COMPRESSION_COUNT ? static_cast<uint8_t>(legacyValue + 1) : LINE_SPACING_120;
    needsResave = true;
  }
  // Front button remap — managed by RemapFrontButtons sub-activity, not in SettingsList.
  frontButtonBack = clamp(doc["frontButtonBack"] | (uint8_t)FRONT_HW_BACK, FRONT_BUTTON_HARDWARE_COUNT, FRONT_HW_BACK);
  frontButtonConfirm =
      clamp(doc["frontButtonConfirm"] | (uint8_t)FRONT_HW_CONFIRM, FRONT_BUTTON_HARDWARE_COUNT, FRONT_HW_CONFIRM);
  frontButtonLeft = clamp(doc["frontButtonLeft"] | (uint8_t)FRONT_HW_LEFT, FRONT_BUTTON_HARDWARE_COUNT, FRONT_HW_LEFT);
  frontButtonRight =
      clamp(doc["frontButtonRight"] | (uint8_t)FRONT_HW_RIGHT, FRONT_BUTTON_HARDWARE_COUNT, FRONT_HW_RIGHT);
  validateFrontButtonMapping(s);

  // Reader font size — an actual point size since 1.5. Files written by 1.4 and
  // earlier hold the old SMALL/MEDIUM/LARGE/EXTRA_LARGE slot in 0..3; no font is
  // renderable at those sizes, so the range is unambiguous and folds to the
  // point sizes those slots used to mean. Drop this once 1.4 upgrades are done.
  uint8_t storedFontSize = doc["fontSize"] | DEFAULT_FONT_POINT_SIZE;
  if (storedFontSize <= LEGACY_FONT_SIZE_MAX) {
    storedFontSize = 12 + storedFontSize * 2;  // 0,1,2,3 -> 12,14,16,18
    needsResave = true;
  }
  fontPointSize = storedFontSize;

  // Font family — uses dynamic getter/setter in SettingsList so the generic loop skips it.
  const uint8_t storedFontFamily = doc["fontFamily"] | STORED_NOTOSANS;
  fontFamily = NOTOSANS;
  // These controls use board-specific display-index mappings and are skipped by
  // the generic settings loop. Persisted action IDs remain stable across boards.
  longPressMenuFunction = clamp(doc["longPressMenuFunction"] | (uint8_t)LP_MENU_DISABLED,
                                (uint8_t)LONG_PRESS_MENU_FUNCTION_COUNT, (uint8_t)LP_MENU_DISABLED);
  shortPwrBtn = clamp(doc["shortPwrBtn"] | (uint8_t)IGNORE, (uint8_t)SHORT_PWRBTN_COUNT, (uint8_t)IGNORE);
  if (BoardConfig::hasHomeKey() && doc["homeButtonLongPressAction"].isNull() &&
      !doc["longPressMenuFunction"].isNull()) {
    static constexpr HomeButtonAction LEGACY[] = {HomeButtonAction::Sync,       HomeButtonAction::Ignore,
                                                  HomeButtonAction::Bookmark,   HomeButtonAction::Dictionary,
                                                  HomeButtonAction::ReaderMenu, HomeButtonAction::CreateClipping};
    if (s.longPressMenuFunction < sizeof(LEGACY) / sizeof(LEGACY[0])) {
      s.homeButtonLongPressAction = static_cast<uint8_t>(LEGACY[s.longPressMenuFunction]);
      needsResave = true;
    }
  }

  // ElementX center double-tap: stock 2.0.0 bound it to ToggleFrontlight,
  // so a stock file carries that binding even when the user never touched
  // the Home-key settings. Adopt the ElementX default (ToggleTouch) once,
  // with its own one-shot marker — NOT under elementxButtonMapMigrated,
  // which the side-button migration already consumed on every ElementX
  // install and which never touched the Home keys. The double-tap is the
  // signal: it must still hold the stock ToggleFrontlight, while tap and
  // hold only need to sit on a known default. Tap accepts stock Home and
  // the ElementX Back; hold accepts every value the legacy hold migration
  // above can produce from longPressMenuFunction (Sync, Ignore, Bookmark,
  // Dictionary, ReaderMenu, CreateClipping), so a user who only set the
  // old stock hold — or only changed tap or hold in the picker to a
  // default — is still adopted. Any other hold value could only come from
  // the Home picker and marks the Home key as user-configured, as does any
  // double-tap value other than the stock ToggleFrontlight; both are
  // preserved, including a deliberate double-tap-to-light. The remaining
  // false positive is a user who deliberately rebuilt a default-looking
  // combination with double-tap ToggleFrontlight; they can re-pick the
  // light in Ajustes -> Botoes. This runs after the legacy hold migration
  // above, so a hold derived from longPressMenuFunction is seen by the
  // test. Files without Home keys already picked up the new struct
  // default in the generic loop.
  elementxHomeDoubleTapMigrated = doc["elementxHomeDoubleTapMigrated"] | (uint8_t)0;
  if (!elementxHomeDoubleTapMigrated) {
    const bool tapIsDefault = homeButtonTapAction == static_cast<uint8_t>(HomeButtonAction::Home) ||
                              homeButtonTapAction == static_cast<uint8_t>(HomeButtonAction::Back);
    const bool holdIsDefault = homeButtonLongPressAction == static_cast<uint8_t>(HomeButtonAction::Sync) ||
                               homeButtonLongPressAction == static_cast<uint8_t>(HomeButtonAction::Ignore) ||
                               homeButtonLongPressAction == static_cast<uint8_t>(HomeButtonAction::Bookmark) ||
                               homeButtonLongPressAction == static_cast<uint8_t>(HomeButtonAction::Dictionary) ||
                               homeButtonLongPressAction == static_cast<uint8_t>(HomeButtonAction::ReaderMenu) ||
                               homeButtonLongPressAction == static_cast<uint8_t>(HomeButtonAction::CreateClipping);
    if (tapIsDefault && holdIsDefault &&
        homeButtonDoubleTapAction == static_cast<uint8_t>(HomeButtonAction::ToggleFrontlight)) {
      homeButtonDoubleTapAction = static_cast<uint8_t>(HomeButtonAction::ToggleTouch);
      needsResave = true;
    }
    elementxHomeDoubleTapMigrated = 1;
    needsResave = true;
  }
  // Owner (1.0.2): the Home double-tap no longer toggles reader touch by default. Drop the old ElementX default once
  // and switch reader touch back on, since that shortcut is how it got switched off unnoticed. A double-tap mapped
  // to anything else is the user's choice and stays.
  elementxTouchShortcutRemoved = doc["elementxTouchShortcutRemoved"] | (uint8_t)0;
  if (!elementxTouchShortcutRemoved) {
    if (homeButtonDoubleTapAction == static_cast<uint8_t>(HomeButtonAction::ToggleTouch)) {
      homeButtonDoubleTapAction = static_cast<uint8_t>(HomeButtonAction::Ignore);
      touchReaderControls = TOUCH_READER_ON;
    }
    elementxTouchShortcutRemoved = 1;
    needsResave = true;
  }

  myStyleValid = doc["myStyleValid"] | 0;
  myStylePoint = doc["myStylePoint"] | static_cast<int>(DEFAULT_FONT_POINT_SIZE);
  myStyleSpacing = doc["myStyleSpacing"] | static_cast<int>(LINE_SPACING_120);
  myStyleMargin = doc["myStyleMargin"] | static_cast<int>(SCREEN_MARGIN_MIN);
  strncpy(myStyleFont, doc["myStyleFont"] | "", sizeof(myStyleFont) - 1);
  myStyleFont[sizeof(myStyleFont) - 1] = '\0';
  nightLightEnabled = (doc["nightLightEnabled"] | 0) ? 1 : 0;
  nightLightFrom = std::min<int>(23, doc["nightLightFrom"] | 22);
  nightLightUntil = std::min<int>(23, doc["nightLightUntil"] | 6);
  nightLightWarmth = std::min<int>(100, doc["nightLightWarmth"] | 80);
  // SD card font family name — not in SettingsList, load manually
  const char* sfn = doc["sdFontFamilyName"] | "";
  strncpy(sdFontFamilyName, sfn, sizeof(sdFontFamilyName) - 1);
  sdFontFamilyName[sizeof(sdFontFamilyName) - 1] = '\0';
  if (sdFontFamilyName[0] == '\0') {
    switch (storedFontFamily) {
      case LEGACY_NOTOSERIF:
        copyToField(sdFontFamilyName, "NotoSerif", sizeof(sdFontFamilyName));
        break;
      case LEGACY_OPENDYSLEXIC:
        copyToField(sdFontFamilyName, "OpenDyslexic", sizeof(sdFontFamilyName));
        break;
    }
  }
  if (storedFontFamily != STORED_NOTOSANS) needsResave = true;
  // Dictionary folder name — uses dynamic getter/setter in SettingsList, load manually
  copyToField(dictionaryName, doc["dictionaryName"] | "", sizeof(dictionaryName));
  copyToField(userName, doc["userName"] | "", sizeof(userName));
  wallpaperMode = (doc["wallpaperMode"] | 0) ? 1 : 0;
  wallpaperRotate = (doc["wallpaperRotate"] | 1) ? 1 : 0;
  wallpaperLast = static_cast<uint8_t>(doc["wallpaperLast"] | 255);
  elementxWallpaperMigrated = doc["elementxWallpaperMigrated"] | (uint8_t)0;
  if (!elementxWallpaperMigrated) {
    // One-time move to the factory default: the 4 built-in wallpapers, rotating, image only.
    sleepScreen = CUSTOM;
    wallpaperMode = 0;
    wallpaperRotate = 1;
    elementxWallpaperMigrated = 1;
    needsResave = true;
  }
  // Language -- stored as code string for stability across enum reorders.
  if (doc["language"].is<const char*>()) {
    language = static_cast<uint8_t>(I18n::languageFromCode(doc["language"].as<const char*>()));
  }

  // Absent means unconfigured, which is the default.
  if (doc["keyboardLayouts"].is<uint16_t>()) {
    keyboardLayouts = doc["keyboardLayouts"].as<uint16_t>();
  }

  if (!bleturner::readJson(ble, doc)) {
    needsResave = true;
  }

  // --- ElementX: one-time migration to the minimal reader footer ---
  // Installs still carrying the CrossPoint 2.0.0 footer defaults (chapter page
  // count and book progress percentage on, clock hidden) are switched to the
  // ElementX minimal footer exactly once. If the user already customised any of
  // these, their choice is kept. The marker makes this run only one time.
  elementxFooterMigrated = doc["elementxFooterMigrated"] | (uint8_t)0;
  if (!elementxFooterMigrated) {
    if (statusBarChapterPageCount == 1 && statusBarBookProgressPercentage == 1 &&
        statusBarClock == STATUS_BAR_CLOCK_HIDE) {
      statusBarChapterPageCount = 0;
      statusBarBookProgressPercentage = 0;
      statusBarClock = STATUS_BAR_CLOCK_RIGHT;
    }
    elementxFooterMigrated = 1;
    needsResave = true;
  }

  // ElementX: one-time move from the old List default to the Toolbar reader menu.
  elementxMenuMigrated = doc["elementxMenuMigrated"] | (uint8_t)0;
  if (!elementxMenuMigrated) {
    if (readerMenuStyle == READER_MENU_LIST) {
      readerMenuStyle = READER_MENU_TOOLBAR;
    }
    elementxMenuMigrated = 1;
    needsResave = true;
  }

  elementxThemeMigrated = doc["elementxThemeMigrated"] | (uint8_t)0;
  if (!elementxThemeMigrated) {
    uiTheme = COVER_GRID;  // regardless of the stock value; the user can pick another theme afterwards
    elementxThemeMigrated = 1;
    needsResave = true;
  }

  if (needsResave) {
    LOG_DBG("CPS", "Resaving settings to update format");
    requestResave();
  }

  LOG_DBG("CPS", "Settings loaded from file");

  return true;
}

CrossPointSettings::StatusBarSpec CrossPointSettings::statusBarSpec() const {
  StatusBarSpec spec;
  spec.showChapterPageCount = statusBarChapterPageCount != 0;
  spec.showBookProgressPercent = statusBarBookProgressPercentage != 0;
  spec.titleMode = statusBarTitle;
  spec.showBattery = statusBarBattery != 0;
  spec.showBatteryPercent = hideBatteryPercentage == HIDE_NEVER;
  spec.clockMode = statusBarClock;
  spec.clock12h = clockFormat == 1;
  spec.progressBarMode = statusBarProgressBar;
  spec.progressBarHeightPx =
      statusBarProgressBar != HIDE_PROGRESS ? static_cast<uint8_t>((statusBarProgressBarThickness + 1) * 2) : 0;
  spec.xtcMode = xtcStatusBarMode;
  return spec;
}

ReaderRenderSpec CrossPointSettings::readerRenderSpec(const uint16_t viewportWidth,
                                                      const uint16_t viewportHeight) const {
  ReaderRenderSpec spec;
  spec.fontId = getReaderFontId();
  spec.lineCompression = getReaderLineCompression();
  spec.characterSpacing = getCharacterSpacing();
  spec.wordSpacingPercent = wordSpacing;
  spec.extraParagraphSpacing = extraParagraphSpacing != 0;
  spec.paragraphIndentSpaces = paragraphIndentSpaces;
  spec.paragraphAlignment = paragraphAlignment;
  spec.viewportWidth = viewportWidth;
  spec.viewportHeight = viewportHeight;
  spec.hyphenationEnabled = hyphenationEnabled != 0;
  spec.embeddedStyle = embeddedStyle != 0;
  // Same layout as Display, so switching between them keeps the section cache.
  spec.imageRendering = imageRendering == IMAGES_DISPLAY_BW ? static_cast<uint8_t>(IMAGES_DISPLAY) : imageRendering;
  // Bionic Reading wins over Focus Reading when both are on (both toggles can
  // be on in settings.json via the flat Settings list); the engine therefore
  // never applies both emphasis rules to the same word.
  spec.bionicReadingEnabled = bionicReadingEnabled != 0;
  spec.focusReadingEnabled = focusReadingEnabled != 0 && bionicReadingEnabled == 0;
  return spec;
}

float CrossPointSettings::getReaderLineCompression() const {
  return LINE_SPACING_MULTIPLIERS[lineSpacing < LINE_COMPRESSION_COUNT ? lineSpacing : LINE_SPACING_120];
}

unsigned long CrossPointSettings::getSleepTimeoutMs() const {
  if (sleepTimeoutMinutes >= SLEEP_TIMEOUT_NEVER_MINUTES) return 0UL;
  const uint8_t minutes =
      std::clamp(sleepTimeoutMinutes, MIN_SLEEP_TIMEOUT_MINUTES, static_cast<uint8_t>(SLEEP_TIMEOUT_NEVER_MINUTES - 1));
  return static_cast<unsigned long>(minutes) * 60UL * 1000UL;
}

int CrossPointSettings::getRefreshFrequency() const {
  switch (refreshFrequency) {
    case REFRESH_1:
      return 1;
    case REFRESH_5:
      return 5;
    case REFRESH_10:
      return 10;
    case REFRESH_15:
    default:
      return 15;
    case REFRESH_30:
      return 30;
    case REFRESH_NEVER:
      // Effectively disables the periodic full refresh; the page counter
      // counts down from here and never reaches the threshold in practice.
      return std::numeric_limits<int>::max();
  }
}

void CrossPointSettings::clearSdFontFamily() {
  sdFontFamilyName[0] = '\0';
  fontPointSize =
      snapToNearestPointSize(BUILTIN_READER_POINT_SIZES, std::size(BUILTIN_READER_POINT_SIZES), fontPointSize);
  saveToFile();
}

int CrossPointSettings::getReaderFontId() const {
  // Check SD card font first
  if (sdFontFamilyName[0] != '\0' && sdFontIdResolver) {
    int id = sdFontIdResolver(sdFontResolverCtx, sdFontFamilyName, fontPointSize);
    if (id != 0) return id;
    // Fall through to built-in if SD font not found
  }
  // Built-in Noto above its flash sizes: the SD extension family, when ensureLoaded() has it resident.
  if (sdFontFamilyName[0] == '\0' && fontPointSize > BUILTIN_READER_MAX_POINT_SIZE && sdFontIdResolver) {
    const int id = sdFontIdResolver(sdFontResolverCtx, NOTO_EXTENSION_FAMILY, fontPointSize);
    if (id != 0) return id;
  }

  // A built-in family only exists at BUILTIN_READER_POINT_SIZES, so a size
  // carried over from an SD family may not be one of them. ensureLoaded()
  // normally persists the snap; snap again here (without allocating — this runs
  // in the page render loop) so rendering is correct even before it has run.
  const uint8_t pt =
      snapToNearestPointSize(BUILTIN_READER_POINT_SIZES, std::size(BUILTIN_READER_POINT_SIZES), fontPointSize);
  switch (pt) {
    case 12:
      return NOTOSANS_12_FONT_ID;
    case 16:
      return NOTOSANS_16_FONT_ID;
    case 18:
      return NOTOSANS_18_FONT_ID;
    case 14:
    default:
      return NOTOSANS_14_FONT_ID;
  }
}

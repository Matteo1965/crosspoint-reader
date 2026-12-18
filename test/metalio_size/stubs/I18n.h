#pragma once
enum class Language { EN, FR, DE, ES, RU, UK, BE, KK, HE, AR, HU };
struct TestI18n {
  Language language = Language::EN;
  Language getLanguage() const { return language; }
};
inline TestI18n I18N;

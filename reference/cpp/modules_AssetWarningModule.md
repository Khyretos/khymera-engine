# khy/modules/AssetWarningModule.h

A red banner along the top while khy::assetwarn has reported a missing asset (task 46c): a game that falls back to stand-in poses or blocks says so on screen, so a screenshot or video made that way can never be mistaken for the real look.

- `class AssetWarningModule : public Module`: The banner module (see the top of this file).
- `static std::string markupFor(const std::string& text)`: The page the banner draws for `text` (lines separated by \n); "" when there is no text. Pure, so a test can read it.

#pragma once

#include <QString>
#include <QStringList>

namespace ccp {

// Reads the user's model files (data only, see docs/ADDING-A-MODEL.md) and hands the valid entries to core/Models.
//
//   { "version": 1, "models": [ { "pid": "0x00b7", "name": "My board", "layout": "tkl" } ] }
//
// `pid` is a number or a hex string ("00b7", "0x00b7"). Unknown fields are ignored. A file that is too big, not
// JSON, of another version or malformed is skipped as a whole, an invalid entry is skipped alone; neither stops the
// app. There is nowhere to put a packet, and "verified" cannot be claimed.
struct ModelFilesReport {
    int files = 0;       // files read
    int accepted = 0;    // models in effect after loading
    QStringList problems; // one human readable line per skipped file or entry
};

constexpr qint64 kMaxModelFileBytes = 64 * 1024;
constexpr int kMaxModelFiles = 32;
constexpr int kMaxModelsPerFile = 64;

// Loads dir/*.json in name order and replaces the custom models. A missing folder is not a problem.
ModelFilesReport loadModelFiles(const QString &dir);

// The folder the app reads: ~/.config/ColorCherryPick/models
QString defaultModelFilesDir();

} // namespace ccp

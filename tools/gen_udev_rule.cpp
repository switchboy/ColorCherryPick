// Prints the udev rule generated from the model table (core/Models.cpp) to stdout.
// With --models-dir DIR the user's model files are included, so their boards get access too:
//   ccp-gen-udev-rule --models-dir ~/.config/ColorCherryPick/models | sudo tee /etc/udev/rules.d/70-cherry-rgb.rules
#include <QCoreApplication>
#include <QTextStream>

#include <cstring>
#include <iostream>

#include "app/ModelFiles.h"
#include "core/Models.h"

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc == 3 && std::strcmp(argv[1], "--models-dir") == 0) {
        const ccp::ModelFilesReport r = ccp::loadModelFiles(QString::fromLocal8Bit(argv[2]));
        for (const QString &p : r.problems) std::cerr << "model files: " << p.toStdString() << "\n";
    } else if (argc != 1) {
        std::cerr << "usage: ccp-gen-udev-rule [--models-dir DIR]\n";
        return 2;
    }
    std::cout << ccp::generateUdevRule();
    return 0;
}

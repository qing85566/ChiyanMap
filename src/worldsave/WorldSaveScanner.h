#pragma once
#include <string>

namespace WorldSaveScanner {
    struct Progress {
        bool isScanning = false;
        bool isCompleted = false;
        int processedChunks = 0;
        int totalChunks = 0;
        float progressFraction = 0.0f;
        float elapsedSeconds = 0.0f;
        std::string statusMessage;
    };

    Progress GetProgress();
    bool HasLocalSave();
    void StartScan();
    void CancelScan();
    void Shutdown();
}

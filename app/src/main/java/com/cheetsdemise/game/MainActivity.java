package com.cheetsdemise.game;

import android.app.NativeActivity;
import android.content.Intent;
import android.os.Bundle;

/** Hosts the native OpenXR game and forwards permission / file-picker results to the bridges. */
public class MainActivity extends NativeActivity {
    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
    }

    @Override public void onRequestPermissionsResult(int requestCode, String[] permissions, int[] grantResults) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults);
        SpeechBridge.onPermissionResult();
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode == SpeechBridge.REQUEST_KEY_FILE) SpeechBridge.onKeyFilePicked(resultCode == RESULT_OK && data != null ? data.getData() : null);
    }
}

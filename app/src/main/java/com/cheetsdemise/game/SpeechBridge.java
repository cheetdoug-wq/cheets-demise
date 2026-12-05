package com.cheetsdemise.game;

import android.Manifest;
import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.media.AudioFormat;
import android.media.AudioRecord;
import android.media.MediaRecorder;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.speech.RecognitionListener;
import android.speech.RecognizerIntent;
import android.speech.SpeechRecognizer;

import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.ArrayList;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Push-to-talk speech for talking to Mags and Dale.
 * 1) Android's built-in recognizer, when the headset has one.
 * 2) Otherwise Wit.ai (free) with a token the player loads from a text file; the token is stored only in
 *    this app's private storage, never in the APK.
 * 3) Otherwise the game falls back to picking lines from a panel (offline, always works).
 * Events go to native code: kind 0 partial, 1 final, 2 error, 3 no match.
 */
public final class SpeechBridge {
    static final int REQUEST_MIC = 41, REQUEST_KEY_FILE = 42;
    private static Activity act;
    private static Handler main;
    private static SpeechRecognizer recognizer;
    private static volatile float level = 0;
    private static volatile boolean witRecording = false;
    private static Thread witThread;
    private static ByteArrayOutputStream witPcm;

    static native void nativeEvent(int kind, String text);

    public static void init(Activity a) { act = a; main = new Handler(Looper.getMainLooper()); }

    private static SharedPreferences prefs() { return act.getSharedPreferences("voice", Activity.MODE_PRIVATE); }
    public static boolean hasKey() { return prefs().getString("wit", "").length() > 8; }
    private static boolean androidAvailable() { try { return SpeechRecognizer.isRecognitionAvailable(act); } catch (Exception e) { return false; } }
    public static String backend() { return androidAvailable() ? "Android speech" : (hasKey() ? "Wit.ai" : "none"); }
    public static boolean micPermitted() { return act.checkSelfPermission(Manifest.permission.RECORD_AUDIO) == PackageManager.PERMISSION_GRANTED; }
    public static void requestMic() { main.post(() -> act.requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO}, REQUEST_MIC)); }
    static void onPermissionResult() { }
    public static float level() { return level; }

    public static void pickKeyFile() {
        main.post(() -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT);
            i.addCategory(Intent.CATEGORY_OPENABLE);
            i.setType("text/*");
            try { act.startActivityForResult(i, REQUEST_KEY_FILE); } catch (Exception e) { nativeEvent(2, "no file picker available"); }
        });
    }
    static void onKeyFilePicked(Uri uri) {
        if (uri == null) return;
        try (InputStream in = act.getContentResolver().openInputStream(uri)) {
            byte[] b = new byte[4096]; int n = in.read(b);
            String key = new String(b, 0, Math.max(0, n), "UTF-8").trim();
            if (key.startsWith("Bearer ")) key = key.substring(7).trim();
            prefs().edit().putString("wit", key).apply();
        } catch (Exception e) { nativeEvent(2, "couldn't read that file"); }
    }

    public static void start() {
        if (!micPermitted()) { nativeEvent(2, "microphone not allowed"); return; }
        if (androidAvailable()) main.post(SpeechBridge::startAndroid);
        else if (hasKey()) startWit();
        else nativeEvent(2, "no speech service");
    }
    public static void stop() {
        if (recognizer != null) main.post(() -> { if (recognizer != null) recognizer.stopListening(); });
        if (witRecording) witRecording = false;   // the recording thread sends the audio
    }
    public static void cancel() {
        if (recognizer != null) main.post(() -> { if (recognizer != null) recognizer.cancel(); });
        witRecording = false; witPcm = null; level = 0;
    }

    // ---------------- Android recognizer
    private static void startAndroid() {
        if (recognizer == null) {
            recognizer = SpeechRecognizer.createSpeechRecognizer(act);
            recognizer.setRecognitionListener(new RecognitionListener() {
                public void onReadyForSpeech(Bundle p) { }
                public void onBeginningOfSpeech() { }
                public void onRmsChanged(float db) { level = Math.max(0f, Math.min(1f, (db + 2f) / 12f)); }
                public void onBufferReceived(byte[] b) { }
                public void onEndOfSpeech() { level = 0; }
                public void onError(int err) {
                    level = 0;
                    if (err == SpeechRecognizer.ERROR_NO_MATCH || err == SpeechRecognizer.ERROR_SPEECH_TIMEOUT) nativeEvent(3, "");
                    else if (err == SpeechRecognizer.ERROR_NETWORK || err == SpeechRecognizer.ERROR_NETWORK_TIMEOUT) nativeEvent(2, "network");
                    else if (err != SpeechRecognizer.ERROR_CLIENT) nativeEvent(2, "recognizer error " + err);
                }
                public void onResults(Bundle r) {
                    ArrayList<String> l = r.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION);
                    if (l != null && !l.isEmpty()) nativeEvent(1, l.get(0)); else nativeEvent(3, "");
                }
                public void onPartialResults(Bundle r) {
                    ArrayList<String> l = r.getStringArrayList(SpeechRecognizer.RESULTS_RECOGNITION);
                    if (l != null && !l.isEmpty()) nativeEvent(0, l.get(0));
                }
                public void onEvent(int t, Bundle b) { }
            });
        }
        Intent i = new Intent(RecognizerIntent.ACTION_RECOGNIZE_SPEECH);
        i.putExtra(RecognizerIntent.EXTRA_LANGUAGE_MODEL, RecognizerIntent.LANGUAGE_MODEL_FREE_FORM);
        i.putExtra(RecognizerIntent.EXTRA_PARTIAL_RESULTS, true);
        i.putExtra(RecognizerIntent.EXTRA_MAX_RESULTS, 1);
        recognizer.startListening(i);
    }

    // ---------------- Wit.ai: record while the talk button is held, then send the audio once
    private static void startWit() {
        if (witRecording) return;
        witRecording = true; witPcm = new ByteArrayOutputStream();
        final String key = prefs().getString("wit", "");
        witThread = new Thread(() -> {
            int rate = 16000;
            int min = AudioRecord.getMinBufferSize(rate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT);
            AudioRecord rec;
            try { rec = new AudioRecord(MediaRecorder.AudioSource.VOICE_RECOGNITION, rate, AudioFormat.CHANNEL_IN_MONO, AudioFormat.ENCODING_PCM_16BIT, Math.max(min, 8192)); }
            catch (Exception e) { witRecording = false; nativeEvent(2, "microphone unavailable"); return; }
            byte[] buf = new byte[3200];
            ByteArrayOutputStream pcm = witPcm;
            try {
                rec.startRecording();
                long t0 = System.currentTimeMillis();
                while (witRecording && System.currentTimeMillis() - t0 < 12000) {
                    int n = rec.read(buf, 0, buf.length);
                    if (n > 0 && pcm != null) {
                        pcm.write(buf, 0, n);
                        double s = 0; for (int i = 0; i + 1 < n; i += 2) { short v = (short) ((buf[i] & 0xff) | (buf[i + 1] << 8)); s += v * (double) v; }
                        level = (float) Math.min(1.0, Math.sqrt(s / (n / 2.0)) / 6000.0);
                    }
                }
            } finally { try { rec.stop(); } catch (Exception ignored) { } rec.release(); level = 0; witRecording = false; }
            if (witPcm == null || pcm.size() < 3200) { nativeEvent(3, ""); return; }   // cancelled or too short
            try {
                HttpURLConnection c = (HttpURLConnection) new URL("https://api.wit.ai/speech?v=20240304").openConnection();
                c.setConnectTimeout(6000); c.setReadTimeout(10000); c.setDoOutput(true); c.setRequestMethod("POST");
                c.setRequestProperty("Authorization", "Bearer " + key);
                c.setRequestProperty("Content-Type", "audio/raw;encoding=signed-integer;bits=16;rate=16000;endian=little");
                c.setRequestProperty("Accept", "application/json");
                try (OutputStream os = c.getOutputStream()) { pcm.writeTo(os); }
                int code = c.getResponseCode();
                if (code == 401 || code == 403) { nativeEvent(2, "the Wit.ai key was rejected"); return; }
                if (code != 200) { nativeEvent(2, "network (" + code + ")"); return; }
                ByteArrayOutputStream body = new ByteArrayOutputStream();
                try (InputStream in = c.getInputStream()) { byte[] b = new byte[4096]; int n; while ((n = in.read(b)) > 0) body.write(b, 0, n); }
                Matcher m = Pattern.compile("\"text\"\\s*:\\s*\"((?:[^\"\\\\]|\\\\.)*)\"").matcher(body.toString("UTF-8"));
                String text = null; while (m.find()) text = m.group(1);
                if (text == null || text.trim().isEmpty()) nativeEvent(3, ""); else nativeEvent(1, text.replace("\\\"", "\"").replace("\\\\", "\\"));
            } catch (Exception e) { nativeEvent(2, "network"); }
        });
        witThread.start();
    }
}

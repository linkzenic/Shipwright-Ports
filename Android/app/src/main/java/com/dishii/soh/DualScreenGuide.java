package com.dishii.soh;

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;
import android.widget.Button;
import android.widget.LinearLayout;

import org.json.JSONObject;
import org.jsoup.Jsoup;
import org.jsoup.nodes.Document;
import org.jsoup.nodes.Element;
import org.jsoup.safety.Safelist;

import java.io.File;
import java.io.IOException;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.ByteArrayOutputStream;
import java.nio.charset.StandardCharsets;
import java.util.ArrayDeque;
import android.util.AtomicFile;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

final class DualScreenGuide extends LinearLayout {
    private static final String ROOT = "The Legend of Zelda: Ocarina of Time";
    private static final String HOST = "https://strategywiki.org";
    private static final String ILLUSTRATED = "https://www.zeldadungeon.net/ocarina-of-time-walkthrough/";
    private final Activity activity;
    private final WebView reader;
    private final SharedPreferences prefs;
    private final ExecutorService network = Executors.newSingleThreadExecutor();
    private final Handler main = new Handler(Looper.getMainLooper());
    private final String key, book;
    private final int quest;
    private int scene;
    private int request;
    private final ArrayDeque<String> history = new ArrayDeque<>();
    private String chapter;
    private boolean loaded;
    private static final String[] DUNGEONS = {"Inside the Deku Tree", "Dodongo's Cavern", "Jabu-Jabu's Belly",
        "Forest Temple", "Fire Temple", "Water Temple", "Spirit Temple", "Shadow Temple", "Bottom of the Well", "Ice Cavern"};
    private static final String OOT_INDEX = "oot/walkthrough";
    private static final String[] OOT_CHAPTERS = {"The Beginning", "Inside the Deku Tree", "Hyrule Castle",
        "Kakariko Village", "Goron City", "The Lost Woods", "Dodongo's Cavern", "Jabu-Jabu's Belly",
        "Temple of Time", "Forest Temple", "Fire Temple", "Ice Cavern", "Water Temple", "Bottom of the Well",
        "Shadow Temple", "Gerudo Fortress", "Spirit Temple", "Ganon's Castle"};
    private static final String MQ_INDEX = "mq/walkthrough";
    private static final String[] MQ_CHAPTERS = {"Inside the Deku Tree", "Dodongo's Cavern", "Jabu-Jabu's Belly",
        "Forest Temple", "Fire Temple", "Ice Cavern", "Water Temple", "Bottom of the Well", "Shadow Temple",
        "Spirit Temple", "Ganon's Castle", "Gerudo Training Grounds"};
    DualScreenGuide(Activity activity, Context context, int quest, int file, int scene, boolean firstOpenAfterLoad) {
        super(context);
        this.activity = activity;
        this.scene = scene;
        this.quest = quest;
        book = quest == 1 ? ROOT + " Master Quest" : ROOT;
        key = "guide." + quest + "." + file;
        prefs = activity.getSharedPreferences("dual-screen-guide", Context.MODE_PRIVATE);
        setOrientation(VERTICAL);
        LinearLayout tools = new LinearLayout(context);
        addView(tools);
        reader = new WebView(context);
            button(tools, "‹ Back", () -> { if (!history.isEmpty()) display(history.pop()); });
            button(tools, "Contents", () -> open(contentsPage()));
            button(tools, "Current dungeon", () -> open(currentChapter()));
            button(tools, "Zelda Dungeon ↗", () -> {
                Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(ILLUSTRATED));
                try { activity.startActivity(intent); } catch (android.content.ActivityNotFoundException ignored) { android.widget.Toast.makeText(activity, "No browser available", android.widget.Toast.LENGTH_SHORT).show(); }
            });
        reader.getSettings().setAllowFileAccess(false);
        reader.getSettings().setAllowContentAccess(false);
        reader.getSettings().setBlockNetworkLoads(true);
        reader.getSettings().setTextZoom(110);
        reader.setWebViewClient(new WebViewClient() {
            @Override public boolean shouldOverrideUrlLoading(WebView view, WebResourceRequest req) {
                Uri link = req.getUrl();
                String path = link.getPath();
                if ("creativecommons.org".equals(link.getHost()) || ("strategywiki.org".equals(link.getHost()) && "/w/index.php".equals(path))) {
                    try { activity.startActivity(new Intent(Intent.ACTION_VIEW,link)); } catch (android.content.ActivityNotFoundException ignored) { }
                    return true;
                }
                if ("strategywiki.org".equals(link.getHost()) && path != null && path.startsWith("/wiki/")) {
                    String page = path.substring(6).replace('_',' ');
                    if (page.equals(ROOT) || page.startsWith(ROOT + "/") || page.startsWith(ROOT + " Master Quest/"))
                        open(page);
                }
                return true;
            }
            @Override public void onPageFinished(WebView view, String url) {
                if (chapter != null && loaded && !MQ_INDEX.equals(chapter) && !OOT_INDEX.equals(chapter)) reader.post(() -> reader.scrollTo(0, prefs.getInt(key + ".scroll." + chapter, 0)));
            }
        });
        addView(reader, new LayoutParams(-1, 0, 1));
        display((quest == 0 || quest == 1) && firstOpenAfterLoad ? contentsPage() : prefs.getString(key, currentChapter()));
    }
    private void button(LinearLayout bar, String title, Runnable action) {
        Button b = new Button(getContext()); b.setText(title); b.setAllCaps(false); b.setTextSize(12); b.setPadding(2,0,2,0); b.setTextColor(0xfff2deb2); b.setBackgroundTintList(android.content.res.ColorStateList.valueOf(0xff273449));
        b.setOnClickListener(v -> action.run()); bar.addView(b, new LayoutParams(0, -2, 1));
    }
    private String contentsPage() {
        if (quest == 0) return OOT_INDEX;
        if (quest == 1) return MQ_INDEX;
        return book + "/Table of Contents";
    }
    private String currentChapter() {
        int dungeon = scene >= 17 && scene <= 24 ? scene - 17 : scene;
        return dungeon >= 0 && dungeon < DUNGEONS.length ? book + "/" + DUNGEONS[dungeon] : contentsPage();
    }
    void updateScene(int scene) { this.scene = scene; }
    void move(int dx,int dy) {
        int key = dx < 0 ? android.view.KeyEvent.KEYCODE_DPAD_LEFT : dx > 0 ? android.view.KeyEvent.KEYCODE_DPAD_RIGHT :
                  dy < 0 ? android.view.KeyEvent.KEYCODE_DPAD_UP : android.view.KeyEvent.KEYCODE_DPAD_DOWN;
        reader.requestFocus();
        reader.dispatchKeyEvent(new android.view.KeyEvent(android.view.KeyEvent.ACTION_DOWN,key));
        reader.dispatchKeyEvent(new android.view.KeyEvent(android.view.KeyEvent.ACTION_UP,key));
    }
    void press() {
        reader.dispatchKeyEvent(new android.view.KeyEvent(0,android.view.KeyEvent.KEYCODE_ENTER));
        reader.dispatchKeyEvent(new android.view.KeyEvent(1,android.view.KeyEvent.KEYCODE_ENTER));
    }
    void remember() {
        if (chapter != null && loaded) prefs.edit().putString(key, chapter).putInt(key + ".scroll." + chapter, reader.getScrollY()).apply();
    }
    void close() { remember(); ++request; network.shutdownNow(); removeView(reader); reader.destroy(); }
    private void show(String body) {
        reader.loadDataWithBaseURL(HOST, "<meta name='viewport' content='width=device-width, initial-scale=1'><style>body{background:#15191e;color:#f0e8da;font:17px/1.5 sans-serif;margin:14px}h1,h2,h3{font-family:serif;color:#ffe3a0}a{color:#9ad7ff}li{margin:.35em 0}table{max-width:100%}</style>" + body, "text/html", "UTF-8", null);
    }
    private void open(String page) {
        if (chapter != null && !chapter.equals(page)) history.push(chapter);
        display(page);
    }
    private JSONObject fetchChapter(String page) throws Exception {
        File dir = new File(activity.getCacheDir(), "strategywiki");
        dir.mkdirs();
        File file = new File(dir, Uri.encode(page) + ".json");
        AtomicFile cache = new AtomicFile(file);
        if (!file.exists() || System.currentTimeMillis()-file.lastModified() > 7L*86400000L) {
            try {
                String json = Jsoup.connect(HOST + "/w/api.php").data("action","parse","prop","text","format","json","redirects","1","page",page)
                    .userAgent("Shipwright-Ports/1.0 (Android walkthrough reader)").ignoreContentType(true).timeout(10000).maxBodySize(4 << 20).execute().body();
                JSONObject parsed = new JSONObject(json).getJSONObject("parse");
                FileOutputStream stream = cache.startWrite();
                try { stream.write(json.getBytes(StandardCharsets.UTF_8)); cache.finishWrite(stream); }
                catch (Exception failed) { cache.failWrite(stream); throw failed; }
                return parsed;
            } catch (Exception e) { if (!file.exists()) throw e; }
        }
        try (FileInputStream input = cache.openRead(); ByteArrayOutputStream out = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[8192]; int n;
            while ((n = input.read(buffer)) != -1) out.write(buffer, 0, n);
            return new JSONObject(out.toString("UTF-8")).getJSONObject("parse");
        }
    }
    private void display(String page) {
        remember(); chapter = page; loaded = false;
        final int id = ++request;
        if ((quest == 0 && OOT_INDEX.equals(page)) || (quest == 1 && MQ_INDEX.equals(page))) {
            Element body = new Element("div");
            body.appendElement("h1").text(quest == 0 ? "Ocarina of Time walkthrough" : "Master Quest walkthrough");
            body.appendElement("small").text(quest == 0 ? "Story walkthrough from StrategyWiki" : "Dungeon guides from StrategyWiki");
            Element chapters = body.appendElement("ol");
            for (String name : (quest == 0 ? OOT_CHAPTERS : MQ_CHAPTERS)) {
                String path = "/wiki/" + (book + "/" + name).replace(' ', '_');
                chapters.appendElement("li").appendElement("a").attr("href", HOST + path).text(name);
            }
            loaded = true;
            show(body.html());
            return;
        }
        show("<p>Loading StrategyWiki…</p>");
        network.execute(() -> {
            try {
                JSONObject parsed = fetchChapter(page);
                String canonical = parsed.getString("title");
                Document doc = Jsoup.parseBodyFragment(parsed.getJSONObject("text").getString("*"), HOST);
                doc.select("script,style,img,figure,.thumb,.mw-editsection,.noprint,.navbox,.nomobile,.toc,.metadata,.t_tag,.header_box,.printfooter,.mw-editsection-like").remove();
                Safelist allowed = new Safelist().addTags("p","div","span","br","b","strong","i","em","h2","h3","h4","ol","ul","li","dl","dt","dd","table","tr","td","th","tbody","a").addAttributes("a","href").addProtocols("a","href","https");
                String title = new Element("h1").text(canonical.substring(canonical.lastIndexOf('/')+1)).outerHtml();
                String credit = "<small><a href='" + HOST + "/w/index.php?title=" + Uri.encode(canonical)
                    + "'>StrategyWiki contributors</a> · <a href='https://creativecommons.org/licenses/by-sa/4.0/'>CC BY-SA 4.0</a> · Text adapted for Ship of Harkinian</small>";
                String body = title + credit + Jsoup.clean(doc.body().html(), HOST, allowed);
                main.post(() -> { if (request == id) { loaded = true; show(body); } });
            } catch (Exception failure) {
                main.post(() -> { if (request == id) show("<p>This chapter could not be loaded. Check your connection or open Contents.</p>"); });
            }
        });
    }
}

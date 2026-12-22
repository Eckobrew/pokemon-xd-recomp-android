package net.pokemonxdpc.port;
import android.content.Context;
import org.json.JSONObject;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.StandardCopyOption;
import java.security.MessageDigest;

/** Streams the APK asset to private storage, publishing it only after verification. */
final class BundledDisc {
    interface Progress { void update(int percent); }
    static File disc(Context c) { return new File(c.getFilesDir(), "bundled-disc/game.rvz"); }
    static JSONObject metadata(Context c) throws Exception {
        try (InputStream in=c.getAssets().open("game.json")) {
            ByteArrayOutputStream bytes=new ByteArrayOutputStream(); byte[] b=new byte[4096]; int n;
            while ((n=in.read(b))!=-1) bytes.write(b,0,n);
            return new JSONObject(bytes.toString("UTF-8"));
        }
    }
    static synchronized void install(Context c, Progress progress) throws Exception {
        JSONObject meta=metadata(c); long size=meta.getLong("size"); String hash=meta.getString("sha256");
        File target=disc(c), dir=target.getParentFile(), marker=new File(dir,"verified.sha256");
        if (target.isFile() && target.length()==size && marker.isFile()
            && new String(Files.readAllBytes(marker.toPath()),StandardCharsets.US_ASCII).equals(hash)) return;
        if (!dir.isDirectory() && !dir.mkdirs()) throw new IOException("Cannot create game data folder.");
        File part=new File(dir,"game.rvz.partial");
        if (part.exists() && !part.delete()) throw new IOException("Cannot restart game data setup.");
        if (dir.getUsableSpace()<size+64L*1024*1024) throw new IOException("Free at least 1 GB of storage, then retry.");
        MessageDigest digest=MessageDigest.getInstance("SHA-256"); long copied=0; int last=-1;
        try {
            try (InputStream in=c.getAssets().open("game.rvz"); FileOutputStream out=new FileOutputStream(part)) {
                byte[] buffer=new byte[1024*1024]; int n;
                while ((n=in.read(buffer))!=-1) {
                    out.write(buffer,0,n); digest.update(buffer,0,n); copied+=n;
                    int percent=(int)(copied*100/size);
                    if (percent!=last) { progress.update(percent); last=percent; }
                }
                out.getFD().sync();
            }
            StringBuilder actual=new StringBuilder();
            for (byte b:digest.digest()) actual.append(String.format(java.util.Locale.ROOT,"%02x",b&255));
            if (copied!=size || !actual.toString().equals(hash)) throw new IOException("Game data verification failed. Please download the APK again.");
            Files.move(part.toPath(),target.toPath(),StandardCopyOption.REPLACE_EXISTING,StandardCopyOption.ATOMIC_MOVE);
            File markerPart=new File(dir,"verified.partial");
            Files.write(markerPart.toPath(),hash.getBytes(StandardCharsets.US_ASCII));
            Files.move(markerPart.toPath(),marker.toPath(),StandardCopyOption.REPLACE_EXISTING,StandardCopyOption.ATOMIC_MOVE);
            android.util.Log.i("XDBundledDisc", "Verified bundled disc: " + copied + " bytes, SHA-256 " + hash);
        } finally { if (part.exists()) part.delete(); }
    }
}

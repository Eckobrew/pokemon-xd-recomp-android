package net.pokemonxdpc.port;
import android.app.Activity;
import android.app.AlertDialog;
import android.os.Bundle;
import android.content.Intent;
import android.widget.*;
import android.view.Gravity;

/** Performs first-launch setup before SDL and native game code start. */
public final class SetupActivity extends Activity {
    private TextView label;
    private ProgressBar progress;
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout box=new LinearLayout(this); box.setOrientation(LinearLayout.VERTICAL); box.setGravity(Gravity.CENTER);
        box.setPadding(64,64,64,64); box.setBackgroundColor(0xff101820);
        label=new TextView(this); label.setTextColor(0xffffffff); label.setTextSize(22);
        label.setText("Preparing Pokémon XD…"); box.addView(label);
        progress=new ProgressBar(this,null,android.R.attr.progressBarStyleHorizontal); progress.setMax(100);
        box.addView(progress,new LinearLayout.LayoutParams(-1,-2)); setContentView(box);
        prepare();
    }
    private void prepare() {
        new Thread(() -> {
            try {
                BundledDisc.install(this,percent -> runOnUiThread(() -> {
                    label.setText("Preparing Pokémon XD… "+percent+"%"); progress.setProgress(percent);
                }));
                runOnUiThread(() -> {
                    if (isFinishing() || isDestroyed()) return;
                    startActivity(new Intent(this,GameActivity.class)); finish();
                });
            } catch (Exception e) {
                android.util.Log.e("XDBundledDisc","Setup failed",e);
                runOnUiThread(() -> {
                    if (isFinishing() || isDestroyed()) return;
                    new AlertDialog.Builder(this).setTitle("Game data setup").setMessage(e.getMessage())
                        .setPositiveButton("Retry",(d,w)->prepare()).setNegativeButton("Close",(d,w)->finish())
                        .setCancelable(false).show();
                });
            }
        },"XD-disc-setup").start();
    }
}

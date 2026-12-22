package net.pokemonxdpc.port;
import dev.encounter.borealis.BorealisActivity;
/** Faithful native build, using the disc installed from this APK. */
public final class GameActivity extends BorealisActivity {
    @Override protected String[] getArguments() {
        return new String[] { "--disc", BundledDisc.disc(this).getAbsolutePath() };
    }
}

package net.pokemonxdpc.port;

import dev.encounter.borealis.BorealisActivity;

/** Direct boot; the native game asks for a disc only when its remembered one is unavailable. */
public final class GameActivity extends BorealisActivity {
    @Override
    protected String[] getArguments() {
        // This edition always uses its own startup and faithful gameplay profile.
        return new String[0];
    }
}

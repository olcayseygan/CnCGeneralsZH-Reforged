package io.github.olcayseygan.zerohourreforged;

/**
 * The update check trusts nothing the channel sends unless Ed25519.verify says so, and Gradle has no test step here,
 * so build-android.sh compiles this beside Ed25519.java with the JDK and runs it before packing the APK. RFC 8032's
 * own test vectors 1 and 2 must pass, and the same signatures over a changed message or with a changed byte must fail.
 */
public final class Ed25519Check {
    private static byte[] hex(String s) {
        byte[] out = new byte[s.length() / 2];
        for (int i = 0; i < out.length; i++)
            out[i] = (byte) Integer.parseInt(s.substring(2 * i, 2 * i + 2), 16);
        return out;
    }

    private static int failures;

    private static void expect(boolean got, boolean want, String what) {
        if (got != want) {
            System.err.println("Ed25519Check: " + what + " gave " + got);
            failures++;
        }
    }

    public static void main(String[] args) {
        String[][] vectors = {
            { "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
              "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b" },
            { "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
              "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00" },
        };
        for (int i = 0; i < vectors.length; i++) {
            byte[] key = hex(vectors[i][0]), message = hex(vectors[i][1]), signature = hex(vectors[i][2]);
            expect(Ed25519.verify(key, message, signature), true, "RFC 8032 test " + (i + 1));
            expect(Ed25519.verify(key, new byte[] { 1, 2, 3 }, signature), false, "test " + (i + 1) + " over another message");
            byte[] bent = signature.clone();
            bent[40] ^= 1;
            expect(Ed25519.verify(key, message, bent), false, "test " + (i + 1) + " with a changed signature");
            expect(Ed25519.verify(hex(vectors[1 - i][0]), message, signature), false, "test " + (i + 1) + " under the other key");
        }
        if (failures > 0)
            System.exit(1);
        System.out.println("Ed25519Check: ok");
    }
}

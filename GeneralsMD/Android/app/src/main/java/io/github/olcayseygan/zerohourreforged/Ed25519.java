package io.github.olcayseygan.zerohourreforged;

import java.math.BigInteger;
import java.security.MessageDigest;
import java.util.Arrays;

/**
 * Ed25519 signature check (RFC 8032, section 5.1.7), for the channel's _versions.json.sig. Android's own
 * providers do not promise Ed25519 on every phone this app runs on (API 33 up), so it is written out here
 * on BigInteger: about forty lines, run once per launch, a few milliseconds.
 */
final class Ed25519 {
    private static final BigInteger P = BigInteger.ONE.shiftLeft(255).subtract(BigInteger.valueOf(19));
    private static final BigInteger L = BigInteger.ONE.shiftLeft(252).add(new BigInteger("27742317777372353535851937790883648493"));
    private static final BigInteger D = BigInteger.valueOf(-121665).multiply(BigInteger.valueOf(121666).modInverse(P)).mod(P);
    private static final BigInteger I = BigInteger.valueOf(2).modPow(P.subtract(BigInteger.ONE).shiftRight(2), P);
    private static final BigInteger TWO = BigInteger.valueOf(2);
    private static final BigInteger[] B;

    static {
        BigInteger by = BigInteger.valueOf(4).multiply(BigInteger.valueOf(5).modInverse(P)).mod(P);
        B = point(recoverX(by, 0), by);
    }

    private Ed25519() {}

    /** True when signature (64 bytes) is publicKey's (32 bytes) over message. */
    static boolean verify(byte[] publicKey, byte[] message, byte[] signature) {
        if (publicKey == null || publicKey.length != 32 || signature == null || signature.length != 64)
            return false;
        BigInteger[] a = decode(publicKey);
        if (a == null)
            return false;
        byte[] rBytes = Arrays.copyOfRange(signature, 0, 32);
        BigInteger s = little(Arrays.copyOfRange(signature, 32, 64));
        if (s.compareTo(L) >= 0)
            return false;
        BigInteger[] r = decode(rBytes);
        if (r == null)
            return false;
        BigInteger k;
        try {
            MessageDigest sha = MessageDigest.getInstance("SHA-512");
            sha.update(rBytes);
            sha.update(publicKey);
            sha.update(message);
            k = little(sha.digest()).mod(L);
        } catch (java.security.NoSuchAlgorithmException e) {
            return false;
        }
        return equal(multiply(B, s), add(r, multiply(a, k)));
    }

    private static BigInteger little(byte[] bytes) {
        byte[] big = new byte[bytes.length];
        for (int i = 0; i < bytes.length; i++)
            big[i] = bytes[bytes.length - 1 - i];
        return new BigInteger(1, big);
    }

    private static BigInteger recoverX(BigInteger y, int sign) {
        if (y.compareTo(P) >= 0)
            return null;
        BigInteger x2 = y.multiply(y).subtract(BigInteger.ONE).multiply(D.multiply(y).multiply(y).add(BigInteger.ONE).modInverse(P)).mod(P);
        if (x2.signum() == 0)
            return sign == 0 ? BigInteger.ZERO : null;
        BigInteger x = x2.modPow(P.add(BigInteger.valueOf(3)).shiftRight(3), P);
        if (!x.multiply(x).subtract(x2).mod(P).equals(BigInteger.ZERO))
            x = x.multiply(I).mod(P);
        if (!x.multiply(x).subtract(x2).mod(P).equals(BigInteger.ZERO))
            return null;
        if (x.testBit(0) != (sign == 1))
            x = P.subtract(x);
        return x;
    }

    private static BigInteger[] decode(byte[] encoded) {
        byte[] copy = encoded.clone();
        int sign = (copy[31] >> 7) & 1;
        copy[31] &= 0x7f;
        BigInteger y = little(copy);
        BigInteger x = recoverX(y, sign);
        return x == null ? null : point(x, y);
    }

    /** Extended coordinates (X, Y, Z, T), x = X/Z, y = Y/Z, xy = T/Z. */
    private static BigInteger[] point(BigInteger x, BigInteger y) {
        return new BigInteger[] { x, y, BigInteger.ONE, x.multiply(y).mod(P) };
    }

    private static BigInteger[] add(BigInteger[] p, BigInteger[] q) {
        BigInteger a = p[1].subtract(p[0]).multiply(q[1].subtract(q[0])).mod(P);
        BigInteger b = p[1].add(p[0]).multiply(q[1].add(q[0])).mod(P);
        BigInteger c = TWO.multiply(p[3]).multiply(q[3]).multiply(D).mod(P);
        BigInteger d = TWO.multiply(p[2]).multiply(q[2]).mod(P);
        BigInteger e = b.subtract(a), f = d.subtract(c), g = d.add(c), h = b.add(a);
        return new BigInteger[] { e.multiply(f).mod(P), g.multiply(h).mod(P), f.multiply(g).mod(P), e.multiply(h).mod(P) };
    }

    private static BigInteger[] multiply(BigInteger[] p, BigInteger s) {
        BigInteger[] q = { BigInteger.ZERO, BigInteger.ONE, BigInteger.ONE, BigInteger.ZERO };
        for (int i = s.bitLength() - 1; i >= 0; i--) {
            q = add(q, q);
            if (s.testBit(i))
                q = add(q, p);
        }
        return q;
    }

    private static boolean equal(BigInteger[] p, BigInteger[] q) {
        return p[0].multiply(q[2]).subtract(q[0].multiply(p[2])).mod(P).signum() == 0
            && p[1].multiply(q[2]).subtract(q[1].multiply(p[2])).mod(P).signum() == 0;
    }
}

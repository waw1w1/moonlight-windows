package com.limelight.binding.video;

import java.io.DataInputStream;
import java.io.FileInputStream;
import java.nio.ByteBuffer;
import java.util.Arrays;

// Run the Android decoders and Kotlin encoder directly on a desktop JVM.
final class AndroidReference {
    private static int rgba(int v, boolean hdr) {
        return hdr ? v : ((v & 0xff00ff00) | ((v >> 16) & 255) | ((v & 255) << 16));
    }

    private static void trace(int sequence, int count, int hash) {
        System.out.println(Integer.toUnsignedString(sequence) + " " + count + " " + Integer.toUnsignedString(hash));
    }

    private static void video(DataInputStream in) throws Exception {
        AdaptiveUpdate.Assembler assembler = null;
        AdaptiveImage previous = null;
        while (in.available() > 0) {
            byte[] bytes = in.readNBytes(in.readUnsignedShort());
            ByteBuffer header = ByteBuffer.wrap(bytes);
            int version = header.getInt(0), sequence = header.getInt(4), hash = 0;
            if (version == 1) {
                LocalUpdatePacket tiles = LocalUpdatePacket.decode(bytes, 96, 54);
                for (int i = 0; i < tiles.x.length; ++i) {
                    for (int n : new int[]{tiles.x[i], tiles.y[i], 16, 16}) hash = 31 * hash + n;
                    for (int j = 0; j < 256; ++j)
                        hash = 31 * hash + rgba(tiles.pixels[i * 256 + j], false);
                }
                trace(sequence, tiles.x.length, hash);
                continue;
            }
            if (sequence == 1) {
                assembler = new AdaptiveUpdate.Assembler(version, version >= 3 ? 3 : 0);
                previous = null;
            }
            boolean hdr = (header.getChar(18) & 4) != 0;
            AdaptiveUpdate update = assembler.receive(bytes, 96, 54, 90, 100000, hdr);
            if (update == null) continue;
            AdaptiveImage image = new AdaptiveImage(update, update.reference == 0 ? null : previous, 96, 54);
            for (AdaptiveImage.Region r : image.regions) {
                for (int n : new int[]{r.x, r.y, r.w, r.h}) hash = 31 * hash + n;
                for (int y = 0; y < r.h; ++y) {
                    for (int x = 0; x < r.w; ++x) {
                        int v = r.pixels == null ? r.color :
                                r.isBitmap() ? r.pixels[y * r.w + x] : r.predict(x + r.x, y + r.y);
                        hash = 31 * hash + rgba(v, hdr);
                    }
                }
            }
            trace(sequence, image.regions.length, hash);
            previous = image;
        }
    }

    private static void audio(DataInputStream in) throws Exception {
        ImaBlock encoder = new ImaBlock();
        short[] pcm = new short[320];
        for (int block = 0; block < 256; ++block) {
            for (int i = 0; i < pcm.length; ++i) pcm[i] = in.readShort();
            if (!Arrays.equals(encoder.encode(pcm, 0x01234567 + block), in.readNBytes(168)))
                throw new AssertionError("Different microphone block " + block);
        }
        if (in.read() != -1) throw new AssertionError("Unexpected microphone data");
    }

    public static void main(String[] args) throws Exception {
        try (DataInputStream updates = new DataInputStream(new FileInputStream(args[0]));
             DataInputStream mic = new DataInputStream(new FileInputStream(args[1]))) {
            video(updates);
            audio(mic);
        }
    }
}

package org.openclaw.claw;

final class UpdateReleasePolicy {
    static boolean validTag(String tag) {
        return tag != null && tag.matches("v[0-9][A-Za-z0-9._-]{0,38}");
    }

    static long buildEpoch(String label) {
        if (label == null || !label.matches("reclaw-build:[0-9]{1,10}")) return 0;
        return Long.parseLong(label.substring("reclaw-build:".length()));
    }

    static boolean newer(long candidate, long installed, long best) {
        return installed > 0 && candidate > installed && candidate > best;
    }
}

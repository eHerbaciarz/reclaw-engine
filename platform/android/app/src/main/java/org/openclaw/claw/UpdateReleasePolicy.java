package org.openclaw.claw;

final class UpdateReleasePolicy {
    static boolean validTag(String tag) {
        return tag != null && tag.matches("v[0-9][A-Za-z0-9._-]{0,38}");
    }

    static long buildEpoch(String label) {
        if (label == null || !label.matches("reclaw-build:[0-9]{1,10}")) return 0;
        return Long.parseLong(label.substring("reclaw-build:".length()));
    }

    static long buildEpoch(String body, String name, String digest, String label) {
        String prefix = "<!-- reclaw-build:", suffix = " " + name + " " + digest + " -->";
        long epoch = 0;
        if (body != null) for (String line : body.split("\\r?\\n")) {
            if (!line.startsWith(prefix) || !line.endsWith(suffix) || line.length() <= prefix.length() + suffix.length()) continue;
            long candidate = buildEpoch("reclaw-build:" + line.substring(prefix.length(), line.length() - suffix.length()));
            if (candidate == 0 || (epoch != 0 && epoch != candidate)) return 0;
            epoch = candidate;
        }
        return epoch != 0 ? epoch : buildEpoch(label);
    }

    static boolean newer(long candidate, long installed, long best) {
        return installed > 0 && candidate > installed && candidate > best;
    }
}

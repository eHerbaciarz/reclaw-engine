package org.openclaw.claw;

public final class UpdateReleasePolicyTest {
    private static void require(boolean value) {
        if (!value) throw new AssertionError("Update policy failed");
    }
    public static void main(String[] args) {
        require(UpdateReleasePolicy.validTag("v0.4.1-alpha"));
        require(!UpdateReleasePolicy.validTag("test-switch"));
        require(!UpdateReleasePolicy.validTag("v1/evil"));
        require(UpdateReleasePolicy.buildEpoch("reclaw-build:100") == 100);
        require(UpdateReleasePolicy.buildEpoch("reclaw-build:xyz") == 0);
        require(UpdateReleasePolicy.buildEpoch("") == 0);
        String name = "reclaw-android.apk", digest = "sha256:" + "a".repeat(64);
        String suffix = " " + name + " " + digest + " -->";
        String record = "<!-- reclaw-build:100" + suffix;
        require(UpdateReleasePolicy.buildEpoch("Notes\r\n" + record, name, digest, null) == 100);
        require(UpdateReleasePolicy.buildEpoch(record, "another.apk", digest, null) == 0);
        require(UpdateReleasePolicy.buildEpoch(record, name, "sha256:" + "b".repeat(64), null) == 0);
        require(UpdateReleasePolicy.buildEpoch(record + "\n<!-- reclaw-build:101" + suffix, name, digest, null) == 0);
        require(UpdateReleasePolicy.buildEpoch("", name, digest, "reclaw-build:100") == 100);
        require(UpdateReleasePolicy.newer(100, 99, 0));
        require(!UpdateReleasePolicy.newer(99, 99, 0));
        require(!UpdateReleasePolicy.newer(98, 99, 0));
        require(!UpdateReleasePolicy.newer(100, 0, 0));
        require(!UpdateReleasePolicy.newer(100, 99, 101));
        System.out.println("Android release policy: PASS (11 assertions)");
    }
}

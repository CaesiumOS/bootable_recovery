package com.android.sampleupdater;

import java.util.List;

/**
 * Stores information about payload that will be given to UpdateEngine.applyPayload(*).
 */
public class PayloadSpec {
    private String mUrl;
    private long mOffset;
    private long mSize;
    private List<String> mProperties;

    public PayloadSpec(Builder b) {
        this.mUrl = b.mUrl;
        this.mOffset = b.mOffset;
        this.mSize = b.mSize;
        this.mProperties = b.mProperties;
    }

    public String getUrl() {
        return mUrl;
    }

    public long getOffset() {
        return mOffset;
    }

    public long getSize() {
        return mSize;
    }

    public List<String> getProperties() {
        return mProperties;
    }

    public static Builder newBuilder() {
        return new Builder();
    }

    public static class Builder {
        private String mUrl;
        private long mOffset;
        private long mSize;
        private List<String> mProperties;

        public Builder() {
        }

        public Builder url(String url) {
            this.mUrl = url;
            return this;
        }

        public Builder offset(long offset) {
            this.mOffset = offset;
            return this;
        }

        public Builder size(long size) {
            this.mSize = size;
            return this;
        }

        public Builder properties(List<String> properties) {
            this.mProperties = properties;
            return this;
        }

        public PayloadSpec build() {
            return new PayloadSpec(this);
        }
    }
}

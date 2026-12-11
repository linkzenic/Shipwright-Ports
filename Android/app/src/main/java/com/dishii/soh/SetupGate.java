package com.dishii.soh;

import java.util.concurrent.CountDownLatch;

/** Failure stays blocked until the user closes the diagnostic dialog. */
final class SetupGate {
    private final CountDownLatch finished = new CountDownLatch(1);
    private boolean failed;
    private boolean ready;
    private boolean closed;

    synchronized void succeed() {
        if (failed || closed) return;
        ready = true;
        finished.countDown();
    }
    synchronized void fail() {
        if (!ready) failed = true;
    }
    synchronized void close() {
        closed = true;
        finished.countDown();
    }
    synchronized boolean isReady() { return ready; }
    boolean awaitReady() {
        try {
            finished.await();
            synchronized (this) { return ready && !failed && !closed; }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return false;
        }
    }
}

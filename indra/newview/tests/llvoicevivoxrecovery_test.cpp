/**
 * @file llvoicevivoxrecovery_test.cpp
 * @brief Unit tests for LLVivoxRecoveryState backoff, retry limits, stability reset, and channel recovery.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Second Life Viewer Source Code
 * Copyright (C) 2026, Linden Research, Inc.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 *
 * Linden Research, Inc., 945 Battery Street, San Francisco, CA  94111  USA
 * $/LicenseInfo$
 */

#include "../llvoicevivoxrecovery.h"

#include <cassert>
#include <cmath>
#include <iostream>

namespace
{
bool approx_equal(float a, float b, float eps = 0.001f)
{
    return std::fabs(a - b) <= eps;
}

void test_isolated_crash_immediate_recovery()
{
    LLVivoxRecoveryState state;
    state.onConnectionEstablished(100.0);

    float delay = -1.0f;
    bool can_retry = state.recordCrashAndCheckCanRetry(150.0, delay);
    assert(can_retry);
    assert(approx_equal(delay, 0.0f));
    assert(state.getRetryCount() == 1);
    assert(!state.hasExceededMaxRetries());
}

void test_exponential_backoff_and_retry_cap()
{
    LLVivoxRecoveryState state;
    const float expected_delays[] = { 0.0f, 5.0f, 15.0f, 30.0f, 60.0f };

    double now = 10.0;
    for (unsigned int i = 0; i < LLVivoxRecoveryState::MAX_DAEMON_RELAUNCH_RETRIES; ++i)
    {
        float delay = -1.0f;
        bool can_retry = state.recordCrashAndCheckCanRetry(now, delay);
        assert(can_retry);
        assert(approx_equal(delay, expected_delays[i]));
        assert(state.getRetryCount() == i + 1);
        now += 1.0;
    }

    assert(state.hasExceededMaxRetries());

    // 6th crash must exceed the 5-attempt cap and stop retrying.
    float delay = -1.0f;
    bool can_retry = state.recordCrashAndCheckCanRetry(now, delay);
    assert(!can_retry);
    assert(approx_equal(delay, 0.0f));
    assert(state.getRetryCount() == LLVivoxRecoveryState::MAX_DAEMON_RELAUNCH_RETRIES + 1);
}

void test_unstable_connections_do_not_reset_retries()
{
    LLVivoxRecoveryState state;

    // Repeated crashes after only 5 seconds connected (< 30s stability threshold)
    // must keep incrementing retry count until max retries is reached.
    double now = 100.0;
    for (unsigned int attempt = 1; attempt <= LLVivoxRecoveryState::MAX_DAEMON_RELAUNCH_RETRIES; ++attempt)
    {
        state.onConnectionEstablished(now);
        now += 5.0; // Unstable: shorter than STABLE_CONNECTION_SECONDS
        float delay = -1.0f;
        bool can_retry = state.recordCrashAndCheckCanRetry(now, delay);
        assert(can_retry);
        assert(state.getRetryCount() == attempt);
    }

    state.onConnectionEstablished(now);
    now += 5.0;
    float delay = -1.0f;
    assert(!state.recordCrashAndCheckCanRetry(now, delay));
}

void test_stable_connection_resets_retry_counter()
{
    LLVivoxRecoveryState state;
    float delay = -1.0f;

    // Simulate 3 rapid crashes
    assert(state.recordCrashAndCheckCanRetry(10.0, delay));
    assert(state.recordCrashAndCheckCanRetry(15.0, delay));
    assert(state.recordCrashAndCheckCanRetry(30.0, delay));
    assert(state.getRetryCount() == 3);

    // Connect and remain stable for >= STABLE_CONNECTION_SECONDS
    state.onConnectionEstablished(50.0);
    assert(state.checkAndResetIfStable(50.0 + LLVivoxRecoveryState::STABLE_CONNECTION_SECONDS));
    assert(state.getRetryCount() == 0);

    // Next isolated crash starts back at attempt 1 with immediate (0s) delay
    assert(state.recordCrashAndCheckCanRetry(120.0, delay));
    assert(state.getRetryCount() == 1);
    assert(approx_equal(delay, 0.0f));
}

void test_manual_reset_clears_retry_cap()
{
    LLVivoxRecoveryState state;
    float delay = -1.0f;

    for (unsigned int i = 0; i <= LLVivoxRecoveryState::MAX_DAEMON_RELAUNCH_RETRIES; ++i)
    {
        state.recordCrashAndCheckCanRetry(static_cast<double>(i), delay);
    }
    assert(state.hasExceededMaxRetries());

    // User toggles voice off/on in Preferences -> fresh retry budget
    state.resetRetries();
    assert(!state.hasExceededMaxRetries());
    assert(state.getRetryCount() == 0);
    assert(state.recordCrashAndCheckCanRetry(100.0, delay));
    assert(approx_equal(delay, 0.0f));
}

void test_channel_snapshot_and_restore()
{
    LLVivoxRecoveryState state;
    assert(!state.hasSavedChannel());
    assert(!state.hasSavedNonSpatialChannel());

    // Empty URI should be ignored
    state.saveChannel("", "secret", false, false, true);
    assert(!state.hasSavedChannel());

    // Spatial parcel channel
    state.saveChannel("sip:confctl-123@bhr.vivox.com", "hash1", true, false, true);
    assert(state.hasSavedChannel());
    assert(!state.hasSavedNonSpatialChannel());
    assert(state.getSavedChannel().mSIPURI == "sip:confctl-123@bhr.vivox.com");
    assert(state.getSavedChannel().mIsSpatial);
    assert(!state.getSavedChannel().mIsP2P);

    // Group call (non-spatial)
    state.saveChannel("sip:confctl-group-456@bhr.vivox.com", "hash2", false, false, true);
    assert(state.hasSavedChannel());
    assert(state.hasSavedNonSpatialChannel());
    assert(state.getSavedChannel().mSIPURI == "sip:confctl-group-456@bhr.vivox.com");
    assert(state.getSavedChannel().mHash == "hash2");
    assert(!state.getSavedChannel().mIsSpatial);
    assert(!state.getSavedChannel().mIsP2P);

    // P2P call (non-spatial, P2P)
    state.saveChannel("sip:xUser123@bhr.vivox.com", "", false, true, false);
    assert(state.hasSavedChannel());
    assert(state.hasSavedNonSpatialChannel());
    assert(state.getSavedChannel().mIsP2P);
    assert(!state.getSavedChannel().mReconnect);

    // Clearing on manual hangup / voice disable
    state.clearSavedChannel();
    assert(!state.hasSavedChannel());
    assert(!state.hasSavedNonSpatialChannel());
}
} // namespace

int main()
{
    test_isolated_crash_immediate_recovery();
    test_exponential_backoff_and_retry_cap();
    test_unstable_connections_do_not_reset_retries();
    test_stable_connection_resets_retry_counter();
    test_manual_reset_clears_retry_cap();
    test_channel_snapshot_and_restore();

    std::cout << "All LLVivoxRecoveryState tests passed!" << std::endl;
    return 0;
}

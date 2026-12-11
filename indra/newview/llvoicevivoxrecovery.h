/**
 * @file llvoicevivoxrecovery.h
 * @brief Recovery state, exponential backoff, and channel snapshot helpers for Vivox voice daemon auto-relaunch.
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

#ifndef LL_VOICE_VIVOX_RECOVERY_H
#define LL_VOICE_VIVOX_RECOVERY_H

#include <string>

class LLVivoxRecoveryState
{
public:
    static constexpr unsigned int MAX_DAEMON_RELAUNCH_RETRIES = 5;
    static constexpr float STABLE_CONNECTION_SECONDS = 30.0f;

    struct SavedChannelState
    {
        bool mValid = false;
        std::string mSIPURI;
        std::string mHash;
        bool mIsSpatial = true;
        bool mIsP2P = false;
        bool mReconnect = true;
    };

    LLVivoxRecoveryState() = default;

    // Backoff schedule for relaunch attempts 1..MAX_DAEMON_RELAUNCH_RETRIES:
    // Attempt 1 (isolated crash): immediate (0s) so voice reconnects within 5s.
    // Subsequent attempts enforce increasing delays: 5s, 15s, 30s, 60s.
    static float getBackoffSeconds(unsigned int attempt)
    {
        switch (attempt)
        {
            case 0:
            case 1:
                return 0.0f;
            case 2:
                return 5.0f;
            case 3:
                return 15.0f;
            case 4:
                return 30.0f;
            default:
                return 60.0f;
        }
    }

    void onConnectionEstablished(double now_seconds)
    {
        mHasConnectedSinceStart = true;
        mConnectedTimestamp = now_seconds;
    }

    bool checkAndResetIfStable(double now_seconds)
    {
        if (mHasConnectedSinceStart && (now_seconds - mConnectedTimestamp) >= static_cast<double>(STABLE_CONNECTION_SECONDS))
        {
            mRelaunchRetries = 0;
            return true;
        }
        return false;
    }

    // Records a daemon crash / launch failure and computes the backoff delay.
    // Returns true if another relaunch attempt is allowed (1..MAX_DAEMON_RELAUNCH_RETRIES),
    // or false if the retry limit has been exceeded.
    bool recordCrashAndCheckCanRetry(double now_seconds, float& out_backoff_seconds)
    {
        checkAndResetIfStable(now_seconds);
        mHasConnectedSinceStart = false;

        ++mRelaunchRetries;
        if (mRelaunchRetries > MAX_DAEMON_RELAUNCH_RETRIES)
        {
            out_backoff_seconds = 0.0f;
            return false;
        }

        out_backoff_seconds = getBackoffSeconds(mRelaunchRetries);
        return true;
    }

    void resetRetries()
    {
        mRelaunchRetries = 0;
        mHasConnectedSinceStart = false;
        mConnectedTimestamp = 0.0;
    }

    unsigned int getRetryCount() const
    {
        return mRelaunchRetries;
    }

    bool hasExceededMaxRetries() const
    {
        return mRelaunchRetries >= MAX_DAEMON_RELAUNCH_RETRIES;
    }

    void saveChannel(const std::string& uri,
                     const std::string& hash,
                     bool is_spatial,
                     bool is_p2p,
                     bool reconnect)
    {
        if (uri.empty())
        {
            return;
        }
        mSavedChannel.mValid = true;
        mSavedChannel.mSIPURI = uri;
        mSavedChannel.mHash = hash;
        mSavedChannel.mIsSpatial = is_spatial;
        mSavedChannel.mIsP2P = is_p2p;
        mSavedChannel.mReconnect = reconnect;
    }

    void clearSavedChannel()
    {
        mSavedChannel.mValid = false;
        mSavedChannel.mSIPURI.clear();
        mSavedChannel.mHash.clear();
        mSavedChannel.mIsSpatial = true;
        mSavedChannel.mIsP2P = false;
        mSavedChannel.mReconnect = true;
    }

    bool hasSavedChannel() const
    {
        return mSavedChannel.mValid && !mSavedChannel.mSIPURI.empty();
    }

    bool hasSavedNonSpatialChannel() const
    {
        return hasSavedChannel() && !mSavedChannel.mIsSpatial;
    }

    const SavedChannelState& getSavedChannel() const
    {
        return mSavedChannel;
    }

private:
    unsigned int mRelaunchRetries = 0;
    bool mHasConnectedSinceStart = false;
    double mConnectedTimestamp = 0.0;
    SavedChannelState mSavedChannel;
};

#endif // LL_VOICE_VIVOX_RECOVERY_H

/**
 * @file llfloaterbuycurrency_test.cpp
 * @brief Regression tests for LLFloaterBuyCurrencyUI error recovery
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

#include "../llviewerprecompiledheaders.h"
#include "../llfloaterbuycurrency.h"
#include "../llcurrencyuimanager.h"

#ifdef LL_STANDALONE_BUYCURRENCY_TEST
#include <tut/tut.hpp>
#else
#include "../test/lltut.h"
#endif

#include <memory>

namespace
{
    LLXMLRPCTransaction::ScriptedResponse makeQuoteSuccess(S32 amount, const std::string& localCost)
    {
        LLXMLRPCTransaction::ScriptedResponse r;
        r.status = LLXMLRPCTransaction::StatusComplete;
        r.response = LLSD::emptyMap();
        r.response["success"] = true;
        r.response["confirm"] = "confirm-token";
        r.response["currency"] = LLSD::emptyMap();
        r.response["currency"]["currencyBuy"] = amount;
        r.response["currency"]["estimatedCost"] = 1000;
        r.response["currency"]["estimatedLocalCost"] = localCost;
        return r;
    }

    LLXMLRPCTransaction::ScriptedResponse makeErrorResponse(const std::string& msg, const std::string& uri = "")
    {
        LLXMLRPCTransaction::ScriptedResponse r;
        r.status = LLXMLRPCTransaction::StatusComplete;
        r.response = LLSD::emptyMap();
        r.response["success"] = false;
        r.response["errorMessage"] = msg;
        r.response["errorURI"] = uri;
        return r;
    }

    LLXMLRPCTransaction::ScriptedResponse makeBuySuccess()
    {
        LLXMLRPCTransaction::ScriptedResponse r;
        r.status = LLXMLRPCTransaction::StatusComplete;
        r.response = LLSD::emptyMap();
        r.response["success"] = true;
        return r;
    }
}

namespace tut
{
    struct buycurrency_data
    {
        std::unique_ptr<LLFloater> mFloater;

        buycurrency_data()
        {
            LLNotificationsUtil::clear();
            LLXMLRPCTransaction::resetMock();
            LLFrameTimer::sSimulatedElapsed = 5.0f;
            LLGridManager::getInstance()->mInOpenSim = false;
            LLGridManager::getInstance()->mInSecondLife = true;
            gStatusBar->mBalance = 500;
            LLStatusBar::sBalanceRequests = 0;

            mFloater.reset(LLFloaterBuyCurrency::buildFloater(LLSD()));
            LLFloaterReg::sBuyCurrencyInstance = mFloater.get();
            mFloater->postBuild();
        }

        ~buycurrency_data()
        {
            LLFloaterReg::sBuyCurrencyInstance = nullptr;
        }
    };

    typedef test_group<buycurrency_data> buycurrency_t;
    typedef buycurrency_t::object buycurrency_object_t;
    buycurrency_t tut_buycurrency("LLFloaterBuyCurrency");

    // 1. Buy error retains floater, preserves amount & target state, refreshes quote, and allows retry
    template<> template<>
    void buycurrency_object_t::test<1>()
    {
        LLFloaterBuyCurrency::handleBuyCurrency(true, true, "That object costs", 2000);
        ensure("floater initially open", !mFloater->mClosed);

        // User enters L$ 1500
        auto* amtEdit = mFloater->getChild<LLLineEditor>("currency_amt");
        amtEdit->simulateTyping("1500");

        // Script: initial quote succeeds, buy fails, refreshed quote succeeds, retry buy succeeds
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeQuoteSuccess(1500, "US$ 6.00"));
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeErrorResponse("Payment processor temporarily unavailable"));
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeQuoteSuccess(1500, "US$ 6.05"));
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeBuySuccess());

        // Frame 1: triggers getCurrencyQuote
        mFloater->draw();
        ensure_equals("first RPC is getCurrencyQuote", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(1));
        ensure_equals("first RPC method", LLXMLRPCTransaction::sMethodsCalled[0], std::string("getCurrencyQuote"));
        ensure("buy_btn disabled while quote in flight", !mFloater->getChildView("buy_btn")->getEnabled());

        // Frame 2: quote completes, buy_btn becomes enabled
        mFloater->draw();
        ensure("buy_btn enabled after quote", mFloater->getChildView("buy_btn")->getEnabled());
        ensure("currency_est visible after quote", mFloater->getChildView("currency_est")->getVisible());

        // User clicks Buy now
        mFloater->getChild<LLUICtrl>("buy_btn")->onCommit();
        ensure_equals("second RPC is buyCurrency", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(2));
        ensure_equals("second RPC method", LLXMLRPCTransaction::sMethodsCalled[1], std::string("buyCurrency"));
        ensure("cannot close while buying", !mFloater->canClose());

        // Frame 3: buyCurrency fails -> error notification shown, floater stays open, quote refresh scheduled
        mFloater->draw();
        ensure("floater remains open on buy error", !mFloater->mClosed);
        ensure_equals("closeFloater not called", mFloater->mCloseCount, 0);
        ensure("floater remains visible on buy error", mFloater->getVisible());
        ensure("can close after buy error", mFloater->canClose());
        ensure_equals("error notification dispatched", LLNotificationsUtil::sNotifications.size(), size_t(1));
        ensure_equals("error notification name", LLNotificationsUtil::sNotifications[0].name, std::string("CouldNotBuyCurrency"));
        ensure_equals("error notification message",
                      LLNotificationsUtil::sNotifications[0].args["MESSAGE"].asString(),
                      std::string("Payment processor temporarily unavailable"));

        // Preserved state & UI visibility
        ensure_equals("entered amount preserved in editor", amtEdit->getText(), std::string("1500"));
        ensure_equals("buying_amount text arg preserved", mFloater->getChild<LLUICtrl>("buying_amount")->mTextArgs["[AMT]"], std::string("1500"));
        ensure_equals("target_price preserved", mFloater->getChild<LLUICtrl>("target_price")->mTextArgs["[AMT]"], std::string("2000"));
        ensure_equals("required_amount preserved", mFloater->getChild<LLUICtrl>("required_amount")->mTextArgs["[AMT]"], std::string("1500"));
        ensure("info_need_more still visible", mFloater->getChildView("info_need_more")->getVisible());
        ensure("currency_amt still visible", mFloater->getChildView("currency_amt")->getVisible());
        ensure("buy_btn disabled during quote refresh", !mFloater->getChildView("buy_btn")->getEnabled());
        ensure("getting_data visible during quote refresh", mFloater->getChildView("getting_data")->getVisible());

        // Rapid extra buy click while quote is refreshing must be ignored
        mFloater->getChild<LLUICtrl>("buy_btn")->onCommit();
        ensure_equals("rapid buy click ignored while unquoted", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(2));

        // Frame 4: starts refreshed getCurrencyQuote with preserved amount
        mFloater->draw();
        ensure_equals("third RPC is refreshed getCurrencyQuote", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(3));
        ensure_equals("third RPC method", LLXMLRPCTransaction::sMethodsCalled[2], std::string("getCurrencyQuote"));
        ensure_equals("refreshed quote preserves amount", LLXMLRPCTransaction::sParamsCalled[2]["currencyBuy"].asInteger(), 1500);
        ensure("buy_btn still disabled while refreshed quote in flight", !mFloater->getChildView("buy_btn")->getEnabled());

        // Frame 5: refreshed quote completes -> buy_btn re-enabled for immediate retry
        mFloater->draw();
        ensure("buy_btn re-enabled after quote refresh", mFloater->getChildView("buy_btn")->getEnabled());
        ensure("currency_est visible after refresh", mFloater->getChildView("currency_est")->getVisible());
        ensure("getting_data hidden after refresh", !mFloater->getChildView("getting_data")->getVisible());

        // Immediate retry buy succeeds and closes floater
        mFloater->getChild<LLUICtrl>("buy_btn")->onCommit();
        ensure_equals("fourth RPC is retry buyCurrency", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(4));
        ensure_equals("fourth RPC method", LLXMLRPCTransaction::sMethodsCalled[3], std::string("buyCurrency"));
        ensure_equals("retry buy preserves amount", LLXMLRPCTransaction::sParamsCalled[3]["currencyBuy"].asInteger(), 1500);

        mFloater->draw();
        ensure("floater closed after successful retry", mFloater->mClosed);
        ensure_equals("success notification dispatched after retry", LLNotificationsUtil::sNotifications.size(), size_t(2));
        ensure_equals("second notification is success", LLNotificationsUtil::sNotifications[1].name, std::string("BuyLindenDollarSuccess"));
    }

    // 2. Quote error retains floater, does NOT loop infinitely, and allows user to edit amount to re-quote
    template<> template<>
    void buycurrency_object_t::test<2>()
    {
        LLFloaterBuyCurrency::handleBuyCurrency(true, false, "", 0);
        auto* amtEdit = mFloater->getChild<LLLineEditor>("currency_amt");
        amtEdit->simulateTyping("1000");

        LLXMLRPCTransaction::sScriptedResponses.push_back(makeErrorResponse("Quote service unavailable"));
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeQuoteSuccess(1200, "US$ 4.80"));

        // Frame 1: starts getCurrencyQuote
        mFloater->draw();
        ensure_equals("quote RPC started", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(1));

        // Frame 2: quote fails
        mFloater->draw();
        ensure("floater remains open on quote error", !mFloater->mClosed);
        ensure_equals("one error notification dispatched", LLNotificationsUtil::sNotifications.size(), size_t(1));
        ensure("buy_btn remains disabled after quote error", !mFloater->getChildView("buy_btn")->getEnabled());
        ensure("getting_data not stuck visible on quote error", !mFloater->getChildView("getting_data")->getVisible());

        // Subsequent frames must NOT re-trigger getCurrencyQuote infinitely
        mFloater->draw();
        mFloater->draw();
        ensure_equals("no infinite quote loop", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(1));
        ensure_equals("no duplicate error notifications", LLNotificationsUtil::sNotifications.size(), size_t(1));

        // Editing amount after quote error triggers a fresh quote
        amtEdit->simulateTyping("1200");
        mFloater->draw();
        ensure_equals("edited amount triggers new quote", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(2));
        mFloater->draw();
        ensure("buy_btn enabled after edited amount quote succeeds", mFloater->getChildView("buy_btn")->getEnabled());
    }

    // 3. Successful purchase still closes the floater and dispatches success notification
    template<> template<>
    void buycurrency_object_t::test<3>()
    {
        LLFloaterBuyCurrency::handleBuyCurrency(true, false, "", 0);
        auto* amtEdit = mFloater->getChild<LLLineEditor>("currency_amt");
        amtEdit->simulateTyping("500");

        LLXMLRPCTransaction::sScriptedResponses.push_back(makeQuoteSuccess(500, "US$ 2.00"));
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeBuySuccess());

        mFloater->draw(); // start quote
        mFloater->draw(); // complete quote
        ensure("buy_btn enabled", mFloater->getChildView("buy_btn")->getEnabled());

        mFloater->getChild<LLUICtrl>("buy_btn")->onCommit(); // start buy
        mFloater->draw(); // complete buy

        ensure("floater closed on purchase success", mFloater->mClosed);
        ensure_equals("closeFloater called once", mFloater->mCloseCount, 1);
        ensure_equals("success notification dispatched", LLNotificationsUtil::sNotifications.size(), size_t(1));
        ensure_equals("success notification name", LLNotificationsUtil::sNotifications[0].name, std::string("BuyLindenDollarSuccess"));
    }

    // 4. User cancellation still closes the floater
    template<> template<>
    void buycurrency_object_t::test<4>()
    {
        LLFloaterBuyCurrency::handleBuyCurrency(true, false, "", 0);
        mFloater->getChild<LLUICtrl>("cancel_btn")->onCommit();

        ensure("floater closed on cancel", mFloater->mClosed);
        ensure_equals("balance refreshed on cancel", LLStatusBar::sBalanceRequests, 1);
    }

    // 5. XMLRPC transport error during buy retains floater and refreshes quote
    template<> template<>
    void buycurrency_object_t::test<5>()
    {
        LLFloaterBuyCurrency::handleBuyCurrency(true, false, "", 0);
        auto* amtEdit = mFloater->getChild<LLLineEditor>("currency_amt");
        amtEdit->simulateTyping("750");

        LLXMLRPCTransaction::ScriptedResponse transportErr;
        transportErr.status = LLXMLRPCTransaction::StatusOtherError;
        transportErr.statusMsg = "Connection timed out";
        transportErr.statusURI = "";

        LLXMLRPCTransaction::sScriptedResponses.push_back(makeQuoteSuccess(750, "US$ 3.00"));
        LLXMLRPCTransaction::sScriptedResponses.push_back(transportErr);
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeQuoteSuccess(750, "US$ 3.00"));

        mFloater->draw(); // start quote
        mFloater->draw(); // complete quote
        mFloater->getChild<LLUICtrl>("buy_btn")->onCommit(); // start buy
        mFloater->draw(); // transport error

        ensure("floater remains open on XMLRPC transport error", !mFloater->mClosed);
        ensure_equals("transport error notification dispatched", LLNotificationsUtil::sNotifications.size(), size_t(1));
        ensure_equals("transport error message",
                      LLNotificationsUtil::sNotifications[0].args["MESSAGE"].asString(),
                      std::string("Connection timed out"));
        ensure_equals("amount preserved after transport error", amtEdit->getText(), std::string("750"));
        ensure("buy_btn disabled while refreshing quote", !mFloater->getChildView("buy_btn")->getEnabled());

        mFloater->draw(); // starts refreshed quote
        ensure_equals("refreshed quote started after transport error", LLXMLRPCTransaction::sMethodsCalled.size(), size_t(3));
        mFloater->draw(); // completes refreshed quote
        ensure("buy_btn re-enabled after transport error quote refresh", mFloater->getChildView("buy_btn")->getEnabled());
    }

#ifdef OPENSIM
    // 6. OpenSim build dispatches CouldNotBuyCurrencyOS with LINK and retains floater on buy error
    template<> template<>
    void buycurrency_object_t::test<6>()
    {
        LLGridManager::getInstance()->mInOpenSim = true;
        LLGridManager::getInstance()->mInSecondLife = false;

        LLFloaterBuyCurrency::buyCurrency();
        auto* amtEdit = mFloater->getChild<LLLineEditor>("currency_amt");
        amtEdit->simulateTyping("800");

        LLXMLRPCTransaction::sScriptedResponses.push_back(makeQuoteSuccess(800, "US$ 3.20"));
        LLXMLRPCTransaction::sScriptedResponses.push_back(makeErrorResponse("OpenSim buy error", "https://grid.example/help"));

        mFloater->draw(); // start quote
        mFloater->draw(); // complete quote
        mFloater->getChild<LLUICtrl>("buy_btn")->onCommit(); // start buy
        mFloater->draw(); // buy fails

        ensure("floater remains open on OpenSim buy error", !mFloater->mClosed);
        ensure_equals("OpenSim error notification dispatched", LLNotificationsUtil::sNotifications.size(), size_t(1));
        ensure_equals("OpenSim notification name", LLNotificationsUtil::sNotifications[0].name, std::string("CouldNotBuyCurrencyOS"));
        ensure_equals("OpenSim notification LINK",
                      LLNotificationsUtil::sNotifications[0].args["LINK"].asString(),
                      std::string("https://grid.example/help"));
    }
#endif

#ifdef LL_STANDALONE_BUYCURRENCY_TEST
    struct buycurrency_registrar
    {
        buycurrency_registrar()
        {
            tut_buycurrency.register_test<1>();
            tut_buycurrency.register_test<2>();
            tut_buycurrency.register_test<3>();
            tut_buycurrency.register_test<4>();
            tut_buycurrency.register_test<5>();
#ifdef OPENSIM
            tut_buycurrency.register_test<6>();
#endif
        }
    };
    static buycurrency_registrar s_buycurrency_registrar;
#endif
}

/**
 * @file llfloaterchangeitemthumbnail_test.cpp
 * @brief LLFloaterChangeItemThumbnail task inventory safety unit tests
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

#include "linden_common.h"
#include "../test/lltut.h"

#include "../llfloaterchangeitemthumbnail.h"

#include "llbutton.h"
#include "llclipboard.h"
#include "lliconctrl.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "llnotificationsutil.h"
#include "lltextbox.h"
#include "llthumbnailctrl.h"

namespace tut
{
    struct change_item_thumbnail_data
    {
        static void setTaskId(LLFloaterChangeItemThumbnail& floater, const LLUUID& task_id)
        {
            floater.mTaskId = task_id;
        }

        static const LLUUID& getTaskId(const LLFloaterChangeItemThumbnail& floater)
        {
            return floater.mTaskId;
        }

        static void setItemList(LLFloaterChangeItemThumbnail& floater, const uuid_set_t& items)
        {
            floater.mItemList = items;
        }

        static void callSetThumbnailId(LLFloaterChangeItemThumbnail& floater, const LLUUID& thumbnail_id)
        {
            floater.setThumbnailId(thumbnail_id);
        }

        static void callStaticSetThumbnailId(const LLUUID& thumbnail_id, const LLUUID& task_id, const LLUUID& item_id)
        {
            LLFloaterChangeItemThumbnail::setThumbnailId(thumbnail_id, task_id, item_id);
        }

        static void callRefreshFromObject(LLFloaterChangeItemThumbnail& floater, LLInventoryObject* obj)
        {
            floater.refreshFromObject(obj);
        }

        static void callOnCopyToClipboard(LLFloaterChangeItemThumbnail& floater)
        {
            LLFloaterChangeItemThumbnail::onCopyToClipboard(&floater);
        }

        static void callOnPasteFromClipboard(LLFloaterChangeItemThumbnail& floater)
        {
            LLFloaterChangeItemThumbnail::onPasteFromClipboard(&floater);
        }

        static bool isUploadLocalEnabled(const LLFloaterChangeItemThumbnail& floater)
        {
            return floater.mUploadLocalBtn && floater.mUploadLocalBtn->getEnabled();
        }

        static bool isUploadSnapshotEnabled(const LLFloaterChangeItemThumbnail& floater)
        {
            return floater.mUploadSnapshotBtn && floater.mUploadSnapshotBtn->getEnabled();
        }

        static bool isUseTextureEnabled(const LLFloaterChangeItemThumbnail& floater)
        {
            return floater.mUseTextureBtn && floater.mUseTextureBtn->getEnabled();
        }

        static bool isCopyToClipboardEnabled(const LLFloaterChangeItemThumbnail& floater)
        {
            return floater.mCopyToClipboardBtn && floater.mCopyToClipboardBtn->getEnabled();
        }

        static bool isPasteFromClipboardEnabled(const LLFloaterChangeItemThumbnail& floater)
        {
            return floater.mPasteFromClipboardBtn && floater.mPasteFromClipboardBtn->getEnabled();
        }

        static bool isRemoveImageEnabled(const LLFloaterChangeItemThumbnail& floater)
        {
            return floater.mRemoveImageBtn && floater.mRemoveImageBtn->getEnabled();
        }
    };

    typedef test_group<change_item_thumbnail_data> change_item_thumbnail_test_t;
    typedef change_item_thumbnail_test_t::object change_item_thumbnail_test_object_t;
    tut::change_item_thumbnail_test_t tut_change_item_thumbnail("LLFloaterChangeItemThumbnail");

    // Verify setThumbnailId with non-null mTaskId returns safely without fatal errors
    template<> template<>
    void change_item_thumbnail_test_object_t::test<1>()
    {
        LLFloaterChangeItemThumbnail floater(LLSD{});
        LLUUID task_id;
        task_id.generate();
        LLUUID item_id;
        item_id.generate();
        LLUUID thumbnail_id;
        thumbnail_id.generate();

        setTaskId(floater, task_id);
        setItemList(floater, { item_id });

        // Must not abort with LL_ERRS() for either setting or removing a thumbnail
        callSetThumbnailId(floater, thumbnail_id);
        callSetThumbnailId(floater, LLUUID::null);
        callStaticSetThumbnailId(thumbnail_id, task_id, item_id);

        ensure("mTaskId remains non-null", getTaskId(floater) == task_id);
    }

    // Verify editing UI controls are disabled when inspecting a task inventory item
    template<> template<>
    void change_item_thumbnail_test_object_t::test<2>()
    {
        LLFloaterChangeItemThumbnail floater(LLSD{});
        floater.postBuild();

        LLUUID task_id;
        task_id.generate();
        LLUUID item_id;
        item_id.generate();
        LLUUID thumbnail_id;
        thumbnail_id.generate();

        LLViewerInventoryItem item(item_id, LLUUID::null, LLPermissions(), LLUUID::null,
            LLAssetType::AT_OBJECT, LLInventoryType::IT_OBJECT, "TaskItem", "", LLSaleInfo(), 0, 0);
        item.setThumbnailUUID(thumbnail_id);

        LLClipboard::instance().reset();
        LLClipboard::instance().addToClipboard(thumbnail_id, LLAssetType::AT_NONE);

        setTaskId(floater, task_id);
        setItemList(floater, { item_id });
        callRefreshFromObject(floater, &item);

        ensure("upload_local disabled for task inventory", !isUploadLocalEnabled(floater));
        ensure("upload_snapshot disabled for task inventory", !isUploadSnapshotEnabled(floater));
        ensure("use_texture disabled for task inventory", !isUseTextureEnabled(floater));
        ensure("remove_image disabled for task inventory", !isRemoveImageEnabled(floater));
        ensure("paste_from_clipboard disabled for task inventory", !isPasteFromClipboardEnabled(floater));
        ensure("copy_to_clipboard remains enabled when thumbnail exists", isCopyToClipboardEnabled(floater));

        // Focus, mouse hover, and copy-to-clipboard must not re-enable paste for task inventory
        floater.onFocusReceived();
        ensure("paste_from_clipboard stays disabled after onFocusReceived", !isPasteFromClipboardEnabled(floater));

        floater.onMouseEnter(0, 0, MASK_NONE);
        ensure("paste_from_clipboard stays disabled after onMouseEnter", !isPasteFromClipboardEnabled(floater));

        callOnCopyToClipboard(floater);
        ensure("paste_from_clipboard stays disabled after onCopyToClipboard", !isPasteFromClipboardEnabled(floater));
    }

    // Verify drag-and-drop texture assignment is rejected for task inventory items
    template<> template<>
    void change_item_thumbnail_test_object_t::test<3>()
    {
        LLFloaterChangeItemThumbnail floater(LLSD{});
        LLUUID task_id;
        task_id.generate();
        LLUUID asset_id;
        asset_id.generate();

        setTaskId(floater, task_id);

        LLViewerInventoryItem texture_item(LLUUID::null, LLUUID::null, LLPermissions(), asset_id,
            LLAssetType::AT_TEXTURE, LLInventoryType::IT_TEXTURE, "Tex", "", LLSaleInfo(), 0, 0);

        EAcceptance accept = ACCEPT_YES_SINGLE;
        std::string tooltip_msg;
        bool handled = floater.handleDragAndDrop(0, 0, MASK_NONE, true, DAD_TEXTURE, &texture_item, &accept, tooltip_msg);

        ensure("handleDragAndDrop returns true", handled);
        ensure_equals("handleDragAndDrop rejects texture drop for task inventory", accept, ACCEPT_NO);
    }

    // Verify normal agent inventory editing controls remain enabled and onOpen clears stale mTaskId
    template<> template<>
    void change_item_thumbnail_test_object_t::test<4>()
    {
        LLFloaterChangeItemThumbnail floater(LLSD{});
        floater.postBuild();

        LLUUID task_id;
        task_id.generate();
        LLUUID item_id;
        item_id.generate();
        LLUUID thumbnail_id;
        thumbnail_id.generate();

        // Simulate prior task inventory inspection
        setTaskId(floater, task_id);

        // Reopen with agent inventory UUID (single selection)
        floater.onOpen(LLSD(item_id));
        ensure("onOpen with UUID clears stale mTaskId", getTaskId(floater).isNull());

        LLViewerInventoryItem item(item_id, LLUUID::null, LLPermissions(), LLUUID::null,
            LLAssetType::AT_OBJECT, LLInventoryType::IT_OBJECT, "AgentItem", "", LLSaleInfo(), 0, 0);
        item.setThumbnailUUID(thumbnail_id);

        LLClipboard::instance().reset();
        LLClipboard::instance().addToClipboard(thumbnail_id, LLAssetType::AT_NONE);

        setItemList(floater, { item_id });
        callRefreshFromObject(floater, &item);

        ensure("upload_local enabled for agent inventory", isUploadLocalEnabled(floater));
        ensure("upload_snapshot enabled for agent inventory", isUploadSnapshotEnabled(floater));
        ensure("use_texture enabled for agent inventory", isUseTextureEnabled(floater));
        ensure("remove_image enabled for agent inventory", isRemoveImageEnabled(floater));
        ensure("paste_from_clipboard enabled for agent inventory when clipboard has contents", isPasteFromClipboardEnabled(floater));
        ensure("copy_to_clipboard enabled for agent inventory", isCopyToClipboardEnabled(floater));
    }

    // Verify bulk selection onOpen clears stale mTaskId and keeps editing enabled for agent inventory
    template<> template<>
    void change_item_thumbnail_test_object_t::test<5>()
    {
        LLFloaterChangeItemThumbnail floater(LLSD{});
        floater.postBuild();

        LLUUID task_id;
        task_id.generate();
        LLUUID item_id_1;
        item_id_1.generate();
        LLUUID item_id_2;
        item_id_2.generate();

        LLViewerInventoryItem item1(item_id_1, LLUUID::null, LLPermissions(), LLUUID::null,
            LLAssetType::AT_OBJECT, LLInventoryType::IT_OBJECT, "Item1", "", LLSaleInfo(), 0, 0);

        // Simulate prior task inventory inspection, then reopen with bulk selection array
        setTaskId(floater, task_id);

        LLSD bulk_key;
        bulk_key.append(item_id_1);
        bulk_key.append(item_id_2);
        floater.onOpen(bulk_key);

        ensure("onOpen with array clears stale mTaskId", getTaskId(floater).isNull());

        setItemList(floater, { item_id_1, item_id_2 });
        callRefreshFromObject(floater, &item1);

        ensure("upload_local enabled for bulk agent inventory selection", isUploadLocalEnabled(floater));
        ensure("upload_snapshot enabled for bulk agent inventory selection", isUploadSnapshotEnabled(floater));
        ensure("use_texture enabled for bulk agent inventory selection", isUseTextureEnabled(floater));
    }
}

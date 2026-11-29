"use strict";

(() => {
    const byId = (id) => document.getElementById(id);
    const listPath = "/api/todo-lists";
    const itemPath = "/api/todo-items";
    const lists = new Map();
    const items = new Map();
    const listStatus = byId("list-status");
    const itemStatus = byId("item-status");
    const moreLists = byId("more-lists");
    const moreItems = byId("more-items");
    const dialog = byId("todo-dialog");
    const dialogForm = byId("dialog-form");
    const dialogTitle = byId("dialog-title");
    const dialogSubmit = byId("dialog-submit");
    const dialogCancel = byId("dialog-cancel");
    let selectedId;
    let listPage = 0;
    let itemPage = 0;
    let listRequest;
    let itemRequest;
    let dialogAction;

    async function api(path, { method = "GET", data, signal } = {}) {
        const options = { method, signal, cache: "no-store" };
        if (data !== undefined) {
            options.headers = { "Content-Type": "application/json" };
            options.body = JSON.stringify(data);
        }
        const response = await fetch(path, options);
        if (response.status === 401) location.replace("/social/login");
        const body = await response.json();
        if (!response.ok) {
            const error = new Error(body.error?.message ?? "The request failed.");
            error.status = response.status;
            throw error;
        }
        return body;
    }

    function element(tag, classes, text = "") {
        const node = document.createElement(tag);
        node.className = classes;
        node.textContent = text;
        return node;
    }

    function action(label, onClick) {
        const button = element("button", "feed-text-action", label);
        button.type = "button";
        button.addEventListener("click", onClick);
        return button;
    }

    async function run(button, status, work) {
        if (button.disabled) return;
        button.disabled = true;
        status.textContent = "";
        try {
            await work();
        } catch (error) {
            status.textContent = error.message || "Try again.";
        } finally {
            button.disabled = false;
        }
    }

    function renderLists() {
        const rows = [];
        for (const list of lists.values()) {
            const row = element("li", "");
            const button = element("button", "todo-list-button", list.title);
            button.type = "button";
            button.setAttribute("aria-current", String(list.id === selectedId));
            button.addEventListener("click", () => selectList(list.id, true));
            row.append(button);
            rows.push(row);
        }
        byId("lists").replaceChildren(...rows);
        const selected = lists.get(selectedId);
        byId("list-detail").hidden = !selected;
        byId("list-empty").hidden = Boolean(selected);
        if (selected) byId("selected-title").textContent = selected.title;
    }

    function renderItems() {
        const rows = [];
        for (const item of items.values()) {
            const row = element("li", "flex flex-wrap items-center justify-between gap-x-3 py-2");
            const label = element("label", "flex min-w-0 flex-1 items-center gap-3 py-2");
            const checkbox = element("input", "size-5 shrink-0 accent-moss");
            checkbox.type = "checkbox";
            checkbox.checked = item.done;
            const title = element("span", "min-w-0 wrap-anywhere", item.title);
            title.classList.toggle("line-through", item.done);
            title.classList.toggle("text-muted", item.done);
            label.append(checkbox, title);
            checkbox.addEventListener("change", () => {
                const done = checkbox.checked;
                const listId = selectedId;
                checkbox.checked = item.done;
                void run(checkbox, itemStatus, async () => {
                    const { data } = await api(itemPath + "/" + item.id, {
                        method: "PATCH", data: { done },
                    });
                    if (listId === selectedId) {
                        item.done = data[0].done;
                        checkbox.checked = item.done;
                        title.classList.toggle("line-through", item.done);
                        title.classList.toggle("text-muted", item.done);
                    }
                });
            });
            const controls = element("div", "ml-auto flex shrink-0");
            const rename = action("Rename", () => edit("item", item));
            rename.setAttribute("aria-label", "Rename " + item.title);
            const remove = action("Delete", () => confirmDelete("item", item));
            remove.setAttribute("aria-label", "Delete " + item.title);
            controls.append(rename, remove);
            row.append(label, controls);
            rows.push(row);
        }
        byId("items").replaceChildren(...rows);
    }

    async function loadLists(page = 1, preferred) {
        listRequest?.abort();
        const request = new AbortController();
        listRequest = request;
        listStatus.textContent = "Loading lists…";
        try {
            const result = await api(listPath + "?page=" + page, { signal: request.signal });
            if (request.signal.aborted) return;
            if (page === 1) lists.clear();
            for (const list of result.data) lists.set(list.id, list);
            if (preferred) lists.set(preferred.id, preferred);
            listPage = page;
            moreLists.hidden = !result.meta.pagination.has_more;
            moreLists.textContent = "Load more lists";
            listStatus.textContent = lists.size ? "" : "No lists yet.";
            const next = preferred?.id ?? (lists.has(selectedId) ? selectedId : lists.keys().next().value);
            if (next !== selectedId) selectList(next);
            else renderLists();
        } catch (error) {
            if (request.signal.aborted) return;
            listStatus.textContent = error.message;
            moreLists.textContent = "Retry loading lists";
            moreLists.hidden = false;
        }
    }

    async function loadItems(page = 1, added) {
        itemRequest?.abort();
        const request = new AbortController();
        itemRequest = request;
        const listId = selectedId;
        moreItems.hidden = true;
        itemStatus.textContent = "Loading items…";
        try {
            const query = new URLSearchParams({ list_id: listId, page });
            const result = await api(itemPath + "?" + query, { signal: request.signal });
            if (request.signal.aborted || listId !== selectedId) return;
            if (page === 1) items.clear();
            for (const item of result.data) items.set(item.id, item);
            if (added) items.set(added.id, added);
            itemPage = page;
            moreItems.hidden = !result.meta.pagination.has_more;
            moreItems.textContent = "Load more items";
            itemStatus.textContent = items.size ? "" : "No items yet. Add one above.";
            renderItems();
        } catch (error) {
            if (request.signal.aborted || listId !== selectedId) return;
            itemStatus.textContent = error.message;
            moreItems.textContent = "Retry loading items";
            moreItems.hidden = false;
        }
    }

    function selectList(id, focus = false) {
        if (selectedId === id) return;
        selectedId = id;
        itemRequest?.abort();
        itemPage = 0;
        items.clear();
        byId("create-item").reset();
        renderLists();
        renderItems();
        if (id !== undefined) {
            if (focus) byId("selected-title").focus();
            void loadItems();
        }
    }

    function setupCreate(form, path, status, createData, afterCreate) {
        const submit = form.querySelector("button[type=submit]");
        form.addEventListener("submit", (event) => {
            event.preventDefault();
            void run(submit, status, async () => {
                const data = createData(form.elements.title.value);
                const response = await api(path, { method: "POST", data });
                if (data.list_id === undefined || data.list_id === selectedId) form.reset();
                await afterCreate(response.data[0]);
            });
        });
    }

    function openDialog(kind, record, deleting, callback) {
        if (dialog.open) return;
        byId("dialog-heading").textContent = (deleting ? "Delete " : "Rename ") + kind;
        byId("dialog-field").hidden = deleting;
        dialogTitle.value = deleting ? "" : record.title;
        dialogTitle.required = !deleting;
        const message = byId("dialog-message");
        message.hidden = !deleting;
        message.textContent = "Delete “" + record.title + "”?" +
            (kind === "list" ? " Remove its items first if the list isn’t empty." : "");
        byId("dialog-error").textContent = "";
        dialogSubmit.textContent = deleting ? "Delete" : "Save changes";
        dialogAction = callback;
        dialog.showModal();
        if (deleting) dialogCancel.focus();
        else {
            dialogTitle.focus();
            dialogTitle.select();
        }
    }

    function edit(kind, record) {
        const collection = kind === "list" ? listPath : itemPath;
        openDialog(kind, record, false, async () => {
            const { data } = await api(collection + "/" + record.id, {
                method: "PATCH", data: { title: dialogTitle.value },
            });
            if (kind === "list") {
                lists.set(record.id, data[0]);
                renderLists();
            } else if (selectedId === record.list_id) {
                items.set(record.id, data[0]);
                renderItems();
            }
        });
    }

    function confirmDelete(kind, record) {
        const collection = kind === "list" ? listPath : itemPath;
        openDialog(kind, record, true, async () => {
            try {
                await api(collection + "/" + record.id, { method: "DELETE" });
            } catch (error) {
                if (kind === "list" && error.status === 409)
                    throw new Error("Remove all items before deleting this list.");
                throw error;
            }
            if (kind === "list") {
                lists.delete(record.id);
                selectList(lists.keys().next().value);
                listPage = 0;
                await loadLists();
            } else if (selectedId === record.list_id) {
                items.delete(record.id);
                renderItems();
                itemPage = 0;
                await loadItems();
            }
        });
    }

    dialogCancel.addEventListener("click", () => dialog.close());
    dialog.addEventListener("cancel", (event) => {
        if (dialogSubmit.disabled) event.preventDefault();
    });
    dialogForm.addEventListener("submit", (event) => {
        event.preventDefault();
        void run(dialogSubmit, byId("dialog-error"), async () => {
            dialogCancel.disabled = true;
            try {
                await dialogAction();
                dialog.close();
            } finally {
                dialogCancel.disabled = false;
            }
        });
    });

    setupCreate(byId("create-list"), listPath, listStatus, (title) => ({ title }),
        (list) => loadLists(1, list));
    setupCreate(byId("create-item"), itemPath, itemStatus, (title) => ({ title, list_id: selectedId }),
        (item) => item.list_id === selectedId ? loadItems(1, item) : undefined);
    byId("rename-list").addEventListener("click", () => edit("list", lists.get(selectedId)));
    byId("delete-list").addEventListener("click", () => confirmDelete("list", lists.get(selectedId)));
    moreLists.addEventListener("click", () => run(moreLists, listStatus, () => loadLists(listPage + 1)));
    moreItems.addEventListener("click", () => run(moreItems, itemStatus, () => loadItems(itemPage + 1)));
    void loadLists();
})();

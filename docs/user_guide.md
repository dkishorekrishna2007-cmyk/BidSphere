# BidSphere User Guide

> **Note:** BidSphere simulates auction bidding using virtual credits. No real money or payment processing occurs.

---

## 1. Registration & Login

### Desktop GUI (`bidsphere_gui.exe`)
1. Launch `.\build\bidsphere_gui.exe`.
2. On the Sign-In screen:
   - Enter a **Username** (no spaces or `|`) and **Password**.
   - To create a new account, choose **BUYER** or **SELLER** in the **Role** dropdown and click **Register**.
   - Click **Login** to enter your dashboard.
   - *(Demo accounts seeded on a new `bidsphere.db`: `seller1` / `pass123` and `buyer1` / `pass123`.)*

### Console CLI (`bidsphere_cli.exe`)
- Select **1. Register** or **2. Login** from the main prompt. Invalid numeric input is caught safely and re-prompted.

---

## 2. Seller Workflow (Creating & Managing Auctions)

1. Log in with a **SELLER** account.
2. Fill out the **Create New Auction** panel (GUI) or choose **5. Create Auction** (CLI):
   - **Title & Description:** Item details.
   - **Type:**
     - `ENGLISH`: Highest bid at closure wins.
     - `RESERVE`: Highest bid wins only if it meets or exceeds **Reserve ($)**.
   - **Start ($):** Minimum initial bid (e.g., `25.00`).
   - **Reserve ($):** Required minimum winning price for `RESERVE` auctions (`0.00` for `ENGLISH`).
   - **Inc ($):** Minimum step above the current highest bid (e.g., `5.00`).
   - **Duration (s):** Countdown length in seconds (e.g., `120`).
3. Click **Create Auction**. Sellers cannot bid on auctions.
4. Sellers can optionally select their own open auction and click **Close Selected** to settle early.

---

## 3. Buyer Workflow (Browsing & Placing Bids)

1. Log in with a **BUYER** account (new buyers start with `$1,000.00` simulated credits).
2. Browse the **Auction Listings** table on the left (filter between **All Auctions** and **Open Only**).
3. Click any auction row to inspect its **Details** and **Bid History** on the right.
4. Enter a bid amount (`>= Min Next Bid` and `<= Simulated Balance`) and click **Place Bid**.
5. Click **+$100 Credits** (or CLI option **4**) anytime to top up simulated bidding credits.

---

## 4. Auction Closure & Winner Determination

- A background timer checks open auctions continuously and closes them automatically when **Time Left** reaches `0s`.
- **English Auction:** If at least one bid was placed, the highest bidder wins (earlier timestamp breaks exact ties). The current leading bid is held in simulated-credit escrow; when a buyer is outbid, their previous escrow is refunded. On closure, the winning escrow remains deducted and the sale is added to the seller's simulated sales total.
- **Reserve Auction:** If the highest bid is below **Reserve ($)**, the auction closes with **No Winner** and the highest bidder's escrow is refunded. If the reserve is met, the highest bidder wins and their escrow remains deducted.

---

## 5. Multi-Client Local TCP Mode

1. Start the server: `.\build\bidsphere_server.exe 8080 bidsphere.db`
2. Connect one or more CLI clients: `.\build\bidsphere_cli.exe --connect 127.0.0.1 8080`
3. Register/Login, create auctions, list items, place bids, and query bid histories concurrently across clients.

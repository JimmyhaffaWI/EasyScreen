# Sharing consent

A short version is shown beside both sharing buttons on the Pi page. This is not legal advice.

## Text for contributors

**Sharing is your choice.** Your Pi collects and learns without the internet. Nothing is sent unless you press
Email, or download a file and send it yourself. The default recipient is easyscreenpi@outlook.com; you can change it.

**What a report can contain**
- Learned signal patterns and how often you marked them police or not police.
- Automatic encounter, background and accuracy counts.
- Software and report format versions.
- "Share what it learned" also includes the month, your selected state, and a random ID for your box.
  The ID is not made from your hardware, but it links the files from the same box.

**What a report leaves out**
GPS coordinates, routes and driving history, home or work locations, device serial numbers, Bluetooth and Wi-Fi
addresses, Wi-Fi passwords and connection details.

**Your email address.** Sending by email shows the project owner your address. Only the report itself is imported
into the Intelligence Manager, so your address is not stored there. The email stays in the owner's mailbox until deleted.

**How it is used.** The project owner keeps submitted reports, combines them, researches them and improves EasyScreen,
including future versions. Improvements are published as open-source software. Your report and the combined
database are not published or distributed. Your identity is not published.

**It is kept.** Imported reports are kept with no removal date, cannot be withdrawn once sent, and the permission
above is permanent.

**By sending a report you agree to this use.**

## Owner decisions (2026-12-22)
- Reports are kept, withdrawal is not offered, permission to use them is permanent.
- The owner copies only the report (pasted report text or the JSON attachment) out of the email. Do not import
  saved `.eml` files: the Intelligence Manager keeps an imported file whole, sender included.

## Checks on each report
Each report carries `consent`, the version of the text above (currently 1). Before it is offered, rows that look like
they hold an email, Bluetooth / Wi-Fi or IP address, or coordinate are left out (`privacy.py`). This is a pattern
check, not a guarantee.

## Not yet built
- A per-item sharing selector (today only individual patterns can be unticked).

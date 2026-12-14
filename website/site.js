// Perch only runs on Windows. Tell visitors on other devices before they download it.
if (!/Windows NT/.test(navigator.userAgent)) document.getElementById('other-device').hidden = false;

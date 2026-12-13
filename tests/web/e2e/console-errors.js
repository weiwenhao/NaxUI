const { expect } = require("@playwright/test");

// Playwright's screenshotter injects a temporary `body {}` stylesheet from its
// utility world to synchronize animations. WebKit logs a CSP rejection for that
// synthetic stylesheet because it has no nonce; it is not page-generated. The
// page's real style/script nonces are asserted separately in web.spec.js.
const WEBKIT_SCREENSHOT_STYLE_CSP_ERROR =
  "console.error: Refused to apply a stylesheet because its hash, its nonce, or 'unsafe-inline' does not appear in the style-src directive of the Content Security Policy.";

function pageErrorsForAssertion(testInfo, errors) {
  if (testInfo.project.name !== "webkit") return errors || [];
  return (errors || []).filter(
    (error) => error !== WEBKIT_SCREENSHOT_STYLE_CSP_ERROR,
  );
}

function expectNoPageErrors(testInfo, errors, label = "browser console/network errors") {
  expect(pageErrorsForAssertion(testInfo, errors), label).toEqual([]);
}

module.exports = {
  WEBKIT_SCREENSHOT_STYLE_CSP_ERROR,
  pageErrorsForAssertion,
  expectNoPageErrors,
};

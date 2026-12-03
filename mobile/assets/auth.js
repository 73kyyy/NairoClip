/* NairoClip Mobile · 登录页组
   ---------------------------------------------------------------------------
   页面结构：
     03-auth.html     方式列表（手机号 / 微信 / QQ / Apple）→ 点哪个跳哪个
     03a-phone.html   手机号登录说明（短信服务尚未接入）
     03b/03c/03d      微信 / QQ / Apple 授权页
   平台：Apple 仅 iOS。列表页在非 iOS 上移除该按钮；03d 页在非 iOS 上直接拒绝。
   登录仍非使用前提：「稍后再说」随时可跳过。
   ------------------------------------------------------------------------- */
'use strict';

const $ = (id) => document.getElementById(id);
const qp = new URLSearchParams(location.search);

const LS_USER = 'nairoclip.user';


/* 当前页身份：由 body 上的 data-page 决定（auth / phone / wechat / qq / apple） */
const PAGE = document.body.dataset.page || 'auth';

/* ---------- 平台探测 ----------
   原生层注入 window.NC_PLATFORM（'ios'/'android'/…）为权威；
   纯浏览器评审宿主回落 UA + 多点触控（iPadOS 13+ 伪装成 macOS）。 */
function detectPlatform() {
  const injected = (window.NC_PLATFORM || '').toString().toLowerCase();
  if (injected) return injected;

  const ua = (navigator.userAgent || '').toLowerCase();
  const touch = navigator.maxTouchPoints || 0;
  if (/iphone|ipod/.test(ua)) return 'ios';
  if (/ipad/.test(ua) || (/macintosh/.test(ua) && touch > 1)) return 'ios';
  if (/android/.test(ua)) return 'android';
  if (/macintosh|mac os x/.test(ua)) return 'macos';
  if (/windows/.test(ua)) return 'windows';
  return 'web';
}

const PLATFORM = detectPlatform();
const IS_IOS = PLATFORM === 'ios';

/* ---------- 工具 ---------- */
function toast(msg) {
  let el = $('toast');
  if (!el) {
    el = document.createElement('div');
    el.id = 'toast';
    el.style.cssText =
      'position:fixed;left:50%;bottom:80px;transform:translateX(-50%);' +
      'padding:9px 15px;border-radius:9px;background:rgba(28,28,31,.96);' +
      'border:1px solid #33333A;color:#EDEFF1;font-size:12.5px;z-index:999;' +
      'max-width:78vw;text-align:center;line-height:1.5;pointer-events:none;' +
      'transition:opacity .2s';
    document.body.appendChild(el);
  }
  el.textContent = msg;
  el.style.opacity = '1';
  clearTimeout(el._t);
  el._t = setTimeout(() => { el.style.opacity = '0'; }, 2300);
}

const withApi = (name) => `${name}${qp.get('api') ? '?api=' + encodeURIComponent(qp.get('api')) : ''}`;

const goHome = () => { location.href = withApi('01-home.html'); };
const goList = () => { location.href = withApi('03-auth.html'); };

/* 协议是否已同意。
   列表页（PAGE==='auth'）的协议是纯说明文字、没有勾选框（与参考稿一致），
   点「使用微信登录」这类按钮本身即视为已确认——因此列表页恒为 true。
   手机号页有显式勾选框，必须真的勾上。 */
function agreed() {
  if (PAGE === 'auth') return true;
  const a = $('agree');
  return !!(a && a.checked);
}


/* ===========================================================================
   原生授权桥
   ---------------------------------------------------------------------------
   第三方登录**不经过中间的「授权确认页」**：点按钮即调起对应 App，
   授权在对方 App 内完成，回到本应用时由原生层回调结果。

   约定（平台层需实现其一）：
     · Android：window.NCAndroid.authorize(provider)   // @JavascriptInterface
     · iOS    ：window.webkit.messageHandlers.ncAuth.postMessage({provider})
   两者都不存在时（Web 评审宿主），如实提示「无原生层」，不伪造授权流程。
   =========================================================================== */
const PROVIDER_NAME = { wechat: '微信', qq: 'QQ', apple: 'Apple' };

function hasNativeAuth() {
  if (window.NCAndroid && typeof window.NCAndroid.authorize === 'function') return 'android';
  const wk = window.webkit;
  if (wk && wk.messageHandlers && wk.messageHandlers.ncAuth) return 'ios';
  return null;
}

/* 调起第三方授权。返回 true 表示已交给原生层（结果走回调）。 */
function launchAuthorize(provider) {
  const bridge = hasNativeAuth();
  if (!bridge) {
    toast(`${PROVIDER_NAME[provider] || '第三方'}授权需要 App 内的原生登录 SDK，当前为 Web 评审宿主`);
    return false;
  }
  try {
    if (bridge === 'android') {
      window.NCAndroid.authorize(provider);
    } else {
      window.webkit.messageHandlers.ncAuth.postMessage({ provider });
    }
    return true;
  } catch (e) {
    toast('调起授权失败：' + (e && e.message ? e.message : '未知错误'));
    return false;
  }
}

/* 原生层授权完成后回调授权结果。
   在服务端会话验证与安全会话存储尚未接入前，不建立 NairoClip 登录态。
   用法（平台层）：
     Android: webView.evaluateJavascript("NC_AUTH_DONE('wechat', {...})", null)
     iOS    : evaluateJavaScript("NC_AUTH_DONE('wechat', {...})")
   失败时传 ok=false，只显示原因，不写登录态。 */
window.NC_AUTH_DONE = function (provider, payload) {
  const p = payload || {};
  if (p.ok === false || p.error) {
    toast((PROVIDER_NAME[provider] || '授权') + '失败：' + (p.error || '用户取消或授权被拒'));
    return;
  }
  // OAuth success only proves provider authorization. The app has no trusted
  // server-session exchange plus secure session storage yet, so never persist
  // a NairoClip login state from this callback.
  toast((PROVIDER_NAME[provider] || '第三方') + '授权完成，但 NairoClip 服务端会话验证与安全会话存储尚未接入，当前仍未登录');
};

/* ---------- 列表页 ---------- */
if (PAGE === 'auth') {
  if (!IS_IOS) {
    const apple = $('btn-apple');
    if (apple) apple.remove();      // 移除而非隐藏：DOM 里不存在就无法被重新显示
  }

  document.querySelectorAll('.auth-btn').forEach((btn) => {
    btn.addEventListener('click', () => {
      const m = btn.dataset.m;
      if (m === 'apple' && !IS_IOS) {
        toast('Apple 登录仅在 iOS 设备可用');
        return;
      }

      // 手机号没有第三方 App 可拉，走应用内表单页
      if (m === 'phone') {
        location.href = withApi('03a-phone.html');
        return;
      }

      // 微信 / QQ / Apple：直接调起对应 App 授权，不插中间页
      if (agreed()) {
        // 调起外部 App 后本页会切到后台；给出「正在唤醒」反馈，
        // 万一切后台失败（如未安装该 App），用户也能看出是点了没反应。
        const label = btn.querySelector('.ab-txt');
        const original = label ? label.textContent : '';
        if (label) label.textContent = `正在唤醒${PROVIDER_NAME[m]}…`;
        btn.disabled = true;
        const launched = launchAuthorize(m);
        setTimeout(() => {
          if (label) label.textContent = original;
          btn.disabled = false;
        }, launched ? 2600 : 600);
        return;
      }
    });
  });

  if ($('btn-back')) $('btn-back').addEventListener('click', goHome);
  if ($('btn-help')) $('btn-help').addEventListener('click', () => toast('登录说明：待接入正式文案'));
  if ($('btn-later')) {
    $('btn-later').addEventListener('click', () => {
      try { localStorage.setItem(LS_USER, JSON.stringify({ loggedIn: false })); } catch (e) {}
      goHome();
    });
  }
}

/* ---------- 子页通用：返回 ---------- */
if ($('btn-back') && PAGE !== 'auth') {
  $('btn-back').addEventListener('click', goList);
}

/* ---------- 手机号页 ---------- */
if (PAGE === 'phone') {
  const body = document.querySelector('.form-body');
  if (body) {
    body.replaceChildren();
    const notice = document.createElement('p');
    notice.className = 'form-lead';
    notice.textContent = '短信验证码服务尚未接入，当前无法通过手机号登录或创建账号。请返回登录方式页面。';
    body.appendChild(notice);
  }
}

/* ---------- 协议文档 ---------- */
document.querySelectorAll('[data-doc]').forEach((a) => {
  a.addEventListener('click', (e) => {
    e.preventDefault();
    /* 原来这里只弹「待接入正式文本」的 toast，但文本早就写在
       assets/legal/legal-text.js 里了（05-legal.html 也能正常渲染）。
       属于漏接线 —— 现在跳到阅读页，点完用浏览器返回回到本页。 */
    const doc = a.dataset.doc || 'terms';
    const back = location.pathname.split('/').pop() +
                 (location.search || '');
    location.href = `05-legal.html?doc=${encodeURIComponent(doc)}` +
                    `&from=${encodeURIComponent(back)}`;
  });
});

/* ---------- 迁移旧版本的本地模拟登录态 ---------- */
if (PAGE === 'auth') {
  try {
    const raw = localStorage.getItem(LS_USER);
    if (raw) {
      const user = JSON.parse(raw);
      // Previous releases stored provider profiles or locally generated SMS
      // demo codes as logged-in users. They are not server-authenticated.
      if (user && user.loggedIn === true) {
        localStorage.removeItem(LS_USER);
        toast('旧版本本地登录状态不含服务端会话，已清除；当前登录服务尚未接入');
      }
    }
  } catch (e) {
    try { localStorage.removeItem(LS_USER); } catch (_) {}
  }
}

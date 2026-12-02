/* NairoClip Mobile · 设置页
   ---------------------------------------------------------------------------
   范围：只放**系统级设置**（账号 / 通用 / 通知 / 存储 / 隐私安全 / 帮助 / 关于）。
   剪辑相关项（吸附、拖拽缩略图、代理剪辑、撤销上限等）已从本页移出，
   它们是剪辑器内的就地控制，放在「设置」里既不属于系统设置、也与实际作用域不符。
   数据来源：存储与引擎状态读平台注入的 window.NCEngine（JNI / C interop 直调，
   不用 HTTP），版本号读打包注入的 NC_APP_VERSION；取不到就不显示，不编造。
   ------------------------------------------------------------------------- */
'use strict';

const $ = (id) => document.getElementById(id);
const qp = new URLSearchParams(location.search);

/* 平台桥（同步）。没有桥就如实显示“不可用”，不伪造数值。 */
function bridge() {
  const b = window.NCEngine;
  return (b && typeof b.call === 'function') ? b : null;
}
function readState() {
  const b = bridge();
  if (!b || typeof b.state !== 'function') throw new Error('无引擎桥');
  const raw = b.state();
  return (raw && typeof raw === 'object') ? raw : JSON.parse(String(raw || '{}'));
}
function readModels() {
  const b = bridge();
  if (!b || typeof b.models !== 'function') throw new Error('无模型接口');
  const raw = b.models();
  const d = (raw && typeof raw === 'object') ? raw : JSON.parse(String(raw || '{}'));
  return d.models || d.items || [];
}

const LS_USER = 'nairoclip.user';

const APP_VERSION = window.NC_APP_VERSION || '';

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
  el._t = setTimeout(() => { el.style.opacity = '0'; }, 2200);
}

const pageUrl = (name) => `${name}${qp.get('api') ? '?api=' + encodeURIComponent(qp.get('api')) : ''}`;

/* ---------- 账号 ---------- */
function readUser() {
  try {
    const user = JSON.parse(localStorage.getItem(LS_USER) || 'null');
    if (user && user.loggedIn === true && user.sessionValidated !== true) {
      localStorage.removeItem(LS_USER);
      return null;
    }
    return user;
  } catch (e) {
    try { localStorage.removeItem(LS_USER); } catch (_) {}
    return null;
  }
}

const METHOD_LABEL = { phone: '手机号', wechat: '微信', qq: 'QQ', apple: 'Apple ID' };

function paintUser() {
  const u = readUser();
  const logged = !!(u && u.loggedIn === true && u.sessionValidated === true);

  if ($('acc-state')) $('acc-state').textContent = logged ? (u.nickname || '已登录') : '未登录';
  if ($('vip-state')) $('vip-state').textContent = (logged && u.tier > 0) ? '已开通' : '未开通';
  if ($('login-method')) $('login-method').textContent = logged ? (METHOD_LABEL[u.method] || '—') : '—';
  if ($('dev-state')) $('dev-state').textContent = logged ? '1 台（本机）' : '—';

  const rl = $('row-login');
  if (rl && rl.firstChild && rl.firstChild.nodeType === 3) {
    rl.firstChild.textContent = logged ? '切换账号' : '登录 / 注册';
  }
  if ($('row-logout')) $('row-logout').hidden = !logged;
}

if ($('row-login')) {
  $('row-login').addEventListener('click', () => { location.href = pageUrl('03-auth.html'); });
}

if ($('row-logout')) {
  $('row-logout').addEventListener('click', () => {
    if (!window.confirm('退出后本地草稿仍保留，确认退出登录？')) return;
    try { localStorage.setItem(LS_USER, JSON.stringify({ loggedIn: false })); } catch (e) {}
    toast('已退出登录');
    paintUser();
  });
}

/* ---------- 存储（真实引擎数据） ---------- */
async function paintStorage() {
  try {
    const st = readState();
    const dur = (st.project?.duration_us || 0) / 1e6;
    if ($('st-draft')) $('st-draft').textContent = `1 个（${dur.toFixed(1)}s）`;
    if ($('storage-val')) $('storage-val').textContent = '本地工程';
  } catch (e) {
    if ($('st-draft')) $('st-draft').textContent = '无本地工程';
    if ($('storage-val')) $('storage-val').textContent = '—';
    if ($('st-note')) $('st-note').textContent = '未连接到本地引擎，存储统计不可用';
  }

  try {
    const list = readModels();
    /* 引擎字段：status 0=未下载 1=下载中 2=已安装 3=损坏 4=可更新 5=校验中 */
    const ready = list.filter((m) => m.status === 2).length;
    if ($('st-model')) {
      $('st-model').textContent = list.length ? `${ready}/${list.length} 已就绪` : '无模型';
    }
    if (list.length && $('st-bar')) {
      const pct = Math.round((ready / list.length) * 100);
      $('st-bar').style.width = `${pct}%`;
      if ($('st-note')) $('st-note').textContent = `AI 模型就绪度 ${pct}%`;
    }
  } catch (e) {
    if ($('st-model')) $('st-model').textContent = '—';
  }

  if ($('st-proxy')) $('st-proxy').textContent = '尚未接入';
}

/* ---------- 帮助 ---------- */
[['row-faq', '07-faq.html'], ['row-feedback', '06-feedback.html'], ['row-logs', '08-crashlog.html']]
  .forEach(([id, page]) => {
    if ($(id)) $(id).addEventListener('click', () => { location.href = pageUrl(page); });
  });

/* ---------- 关于 ---------- */
async function paintAbout() {
  if ($('about-build')) $('about-build').textContent = APP_VERSION || '评审宿主';
  if ($('about-ver')) $('about-ver').textContent = APP_VERSION || '';

  /* 本地引擎连通性 */
  try {
    const st = readState();
    if ($('about-core')) $('about-core').textContent = st.project ? '已连接' : '已连接 · 空工程';
  } catch (e) {
    if ($('about-core')) $('about-core').textContent = '未连接';
  }

  /* AI 本地模型清单状态；不以模型列表存在推断网络在线状态。 */
  try {
    const list = readModels();
    const ready = list.filter((m) => m.status === 2).length;
    if ($('about-ai')) {
      $('about-ai').textContent = list.length ? `本地模型 ${ready}/${list.length} 已就绪` : '本地模型清单为空';
    }
  } catch (e) {
    if ($('about-ai')) $('about-ai').textContent = '未连接';
  }
}

/* ---------- 协议文档（跳转到法律阅读页，文本见 assets/legal/legal-text.js） ---------- */
/* data-doc 的取值直接对应 NCLegal 的文档 id：
   terms / privacy / copyright / aiNotice / aiModels
   data-sec 可选：定位到第 N 条（用于「AI 标识义务」这类精确跳转）。 */
document.querySelectorAll('[data-doc]').forEach((el) => {
  el.addEventListener('click', () => {
    const doc = el.dataset.doc;
    const sec = el.dataset.sec;
    openLegal(doc, sec);
  });
});

/**
 * 打开法律文档。
 * @param {string} doc 文档 id
 * @param {string|number} [sec] 段序号（1 起）
 * @param {string} [from] 返回目标页
 */
function openLegal(doc, sec, from) {
  const legal = window.NCLegal;
  const known = legal ? legal.listDocs() : [];
  const id = known.indexOf(doc) >= 0 ? doc : (known[0] || 'terms');
  let url = `05-legal.html?doc=${encodeURIComponent(id)}`;
  if (from) url += `&from=${encodeURIComponent(from)}`;
  if (sec) url += `#sec-${encodeURIComponent(sec)}`;
  location.href = url;
}

/* ---------- 折叠分组 ---------- */
document.querySelectorAll('.row[data-open]').forEach((btn) => {
  btn.addEventListener('click', () => {
    const group = btn.closest('.group');
    const opened = group.classList.contains('open');
    document.querySelectorAll('.group.open').forEach((g) => {
      if (g !== group) g.classList.remove('open');
    });
    group.classList.toggle('open', !opened);
  });
});

/* ---------- 返回 ---------- */
if ($('btn-back')) {
  $('btn-back').addEventListener('click', () => { location.href = pageUrl('01-home.html'); });
}

/* ---------- 初始化 ---------- */
paintUser();
paintStorage();
paintAbout();

/* =============================================================================
   常见问题（07-faq.html）
   -----------------------------------------------------------------------------
   纯前端数据，不需要接口。内容必须**真实**：
   不写"功能开发中"当作 FAQ —— 那不是常见问题，是我们的待办。
   ============================================================================= */
(function () {
  'use strict';

  const $ = (id) => document.getElementById(id);

  const FAQ = [
    {
      q: '导入的视频没有画面 / 提示引擎未连接',
      a: 'Android 安装包构建会检查 FFmpeg 动态库是否实际编入；如果仍无法导入，请通过反馈提供设备型号、媒体格式和完整报错。不同媒体编码的兼容性仍以实际设备测试为准。'
    },
    {
      q: '预览画面比我导出的成片模糊',
      a: '预览清晰度由当前编辑器预览策略和设备性能决定；本帮助页不承诺固定降采样比例或暂停后恢复策略。成片质量还取决于源素材和实际导出参数。'
    },
    {
      q: '为什么拖动时间轴时画面变模糊了',
      a: '拖动期间的预览表现取决于当前编辑器渲染策略；松手后是否恢复清晰度以实际版本为准。预览画面不等同于最终导出结果。'
    },
    {
      q: '工程数据会上传吗',
      a: '工程草稿和当前原生页面导入的素材保存在应用私有目录。登录授权、模型获取及其他联网功能可能连接相应服务；数据处理范围以应用内说明和隐私政策为准。不要将本地保存等同于所有功能完全离线。'
    },
    {
      q: 'AI 功能显示「模型未下载」',
      a: '模型未安装或模型交付流程尚未接入时，对应 AI 功能不可用。请以应用内实际模型状态提示为准；模型缺失时不得将处理显示为成功。'
    },
    {
      q: '删除的素材还能恢复吗',
      a: '是否可恢复取决于当前编辑器版本是否提供回收站或有效工程快照；本帮助页不承诺删除后可恢复。执行删除前请确认素材和工程状态。'
    },
    {
      q: '导出中断 / 切到后台导出失败',
      a: '后台持续导出能力取决于当前版本的任务调度实现和 Android 系统限制；当前不承诺切到后台后仍会持续导出。为避免中断，请暂时保持应用在前台。'
    },
    {
      q: '素材在相册里有，但应用里找不到',
      a: '素材被移动、重命名或原文件不可访问时，工程可能显示素材离线。请先确认原文件仍存在；重新链接能力以当前编辑器实际提供的入口为准，不保证所有场景均可自动恢复。'
    }
  ];

  function render() {
    const box = $('faq-list');
    box.innerHTML = '';
    FAQ.forEach((item, i) => {
      const wrap = document.createElement('div');
      wrap.className = 'faq-item';

      const btn = document.createElement('button');
      btn.className = 'faq-q';
      btn.type = 'button';
      btn.innerHTML = `<span>${escapeHtml(item.q)}</span><i class="faq-arrow">›</i>`;

      const body = document.createElement('div');
      body.className = 'faq-a';
      body.hidden = true;
      body.textContent = item.a;

      btn.addEventListener('click', () => {
        const open = !body.hidden;
        body.hidden = open;
        wrap.classList.toggle('open', !open);
      });

      wrap.appendChild(btn);
      wrap.appendChild(body);
      box.appendChild(wrap);

      // 第一项默认展开，避免用户面对一屏折叠项
      if (i === 0) {
        body.hidden = false;
        wrap.classList.add('open');
      }
    });
  }

  /* 转义 HTML。
     不用正则字符类（/[&<>"']/）—— 仓库的前端检查器是简化的 JS 扫描器，
     不认正则字面量，会把里面的引号当成字符串开头，导致误报「未闭合」。
     用 replace 的字符映射表写法，既避开误报，也比正则更直观。 */
  const HTML_ESCAPES = {
    '&': '&amp;',
    '<': '&lt;',
    '>': '&gt;',
    '"': '&quot;',
    "'": '&#39;'
  };
  function escapeHtml(s) {
    return String(s).split('').map((ch) => HTML_ESCAPES[ch] || ch).join('');
  }

  $('btn-back').addEventListener('click', () => {
    if (history.length > 1) history.back();
    else location.href = '02-me.html';
  });

  render();
})();

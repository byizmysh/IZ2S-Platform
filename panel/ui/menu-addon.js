'use strict';
globalThis.IZ2S_MENU_ADDON = {
  create({document, api, openLibrary, openFtp}) {
    const $ = id => document.getElementById('addon-' + id);
    const t = value => globalThis.RUN21_LANGUAGE?.t(value) || value;
    let meta = null, pending = false, result = null, message = '', tone = 'info';
    let technical = '', finishedAction = '';
    const modes = {iz2s: 'IZ2S menu', kaihen: 'KaiHEN', dual: 'DualBoot menu',
      invalid: 'Mode setting needs repair', other: 'Another menu is installed', missing: 'Menu file is missing'};
    function render() {
      const locked = pending || !meta;
      for (const control of $('form').querySelectorAll('input, button, select')) control.disabled = locked;
      $('apply').disabled = locked || meta?.preview || !$('root').value.trim();
      $('verify').disabled = locked || !$('root').value.trim();
      $('update').disabled = locked || meta?.preview || !$('root').value.trim();
      $('update').hidden = result?.modeSetting !== 'invalid';
      $('recover').disabled = locked || meta?.preview || !$('root').value.trim();
      $('preview').hidden = !meta?.preview;
      $('form').setAttribute('aria-busy', String(pending));
      $('result').hidden = !message;
      $('result').dataset.tone = tone;
      $('message').textContent = t(message);
      $('technical').hidden = !technical;
      $('error-detail').textContent = technical;
      $('finish').hidden = tone !== 'success' || !['install', 'repair', 'restore'].includes(finishedAction);
      $('chooser-controls').hidden = result?.selectedMenu !== 'dual';
      $('details').hidden = !result;
      $('current-mode').textContent = result?.selectedMenu ? t(modes[result.selectedMenu] || result.selectedMenu) : t('Not checked');
      $('upstream-version').textContent = result?.kaihenVersion || meta?.upstreamVersion || '—';
      $('package-version').textContent = meta?.version || '—';
    }
    function changed() {result = null; message = ''; technical = ''; tone = 'info'; finishedAction = ''; render();}
    async function operation(action) {
      if (pending || !meta) return;
      pending = true; technical = ''; tone = 'info'; finishedAction = '';
      message = action === 'status' || action === 'verify' ? 'Checking menu files…' : 'Writing and verifying SD files. Keep the card connected.';
      render();
      try {
        const body = {sdRoot: $('root').value.trim()};
        if (action === 'reset') {body.mode='dual'; action='install';}
        const archive = $('archive').value.trim();
        if (archive) body.upstreamArchive = archive;
        const value = await api('/api/menu-addon/' + action, body);
        result = value;
        finishedAction = action;
        tone = ['install', 'repair', 'restore', 'recover'].includes(action) ? 'success' : 'info';
        message = (action === 'repair' || (action === 'install' && ['iz2s','kaihen'].includes(value.selectedMenu))) ? 'IZ2S was updated. The current menu mode was kept.'
          : action === 'install' ? 'DualBoot is installed on the SD card.'
          : action === 'restore' ? 'The original KaiHEN menu is restored.'
          : action === 'recover' ? 'Interrupted writes have been recovered. Check the card before installing again.'
          : action === 'verify' ? 'Package and KaiHEN files verified. Console launch still needs testing.' : 'Saved menu status loaded.';
        if (action !== 'status') {
          try {
            const state = await api('/api/menu-addon/status', {sdRoot: body.sdRoot,
              ...(archive ? {upstreamArchive: archive} : {})});
            result = {...value, ...state};
          } catch (error) {
            tone = 'attention';
            message = 'The operation completed, but the SD card status could not be refreshed. Check SD files again.';
            technical = error.message;
          }
        }
      } catch (error) {
        result = null; tone = 'error'; message = 'The operation did not complete. Review the details below.';
        technical = error.message;
      } finally {pending = false; render();}
    }
    $('form').onsubmit = event => {event.preventDefault(); void operation('install');};
    $('verify').onclick = () => operation('verify');
    $('update').onclick = () => operation('reset');
    $('recover').onclick = () => operation('recover');
    $('root').oninput = changed;
    $('archive').oninput = changed;
    $('refresh-cards').onclick = async () => {
      pending = true; render();
      try {
        const value = await api('/api/menu-addon/mounts');
        $('cards').replaceChildren(...value.mounts.map(root => {const node = document.createElement('option'); node.value = root; return node;}));
        if (!$('root').value && value.mounts.length === 1) $('root').value = value.mounts[0];
        message = value.mounts.length ? 'SD card folders found. Choose your card below.' : 'No KaiHEN card found automatically. Enter the mounted card folder.';
        tone = 'info'; technical = '';
      } catch (error) {tone = 'error'; message = 'Cannot list SD cards.'; technical = error.message;}
      finally {pending = false; render();}
    };
    $('library').onclick = openLibrary;
    $('ftp').onclick = () => openFtp();
    function updateAccess(preview) { $('ftp').disabled = preview; }
    async function load() {
      try {meta = await api('/api/menu-addon'); updateAccess(meta.preview);}
      catch (error) {message = 'Cannot load the menu package.'; technical = error.message; tone = 'error';}
      render();
    }
    window.addEventListener('run21:languagechange', render);
    void load();
    return {render, reload: load};
  },
};

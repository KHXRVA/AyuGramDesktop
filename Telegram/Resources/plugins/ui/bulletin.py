import yoru


def _show(kind, text, button='', on_click=None, duration=0):
    yoru.post('toast', kind=kind, text=str(text), button=str(button), callback=yoru.callback(on_click), duration=int(duration or 0))


class BulletinHelper:
    DURATION_SHORT = 1500
    DURATION_LONG = 2750
    DURATION_PROLONG = 5000

    @classmethod
    def show_info(cls, message, fragment=None, *args, **kwargs):
        _show('info', message)

    @classmethod
    def show_error(cls, message, fragment=None, *args, **kwargs):
        _show('error', message)

    @classmethod
    def show_success(cls, message, fragment=None, *args, **kwargs):
        _show('success', message)

    @classmethod
    def show_simple(cls, text, icon_res_id=0, fragment=None, *args, **kwargs):
        _show('info', text)

    @classmethod
    def show_two_line(cls, title, subtitle, icon_res_id=0, fragment=None, *args, **kwargs):
        _show('info', '%s\n%s' % (title, subtitle))

    @classmethod
    def show_with_button(cls, text, icon_res_id=0, button_text='', on_click=None, fragment=None, duration=2750):
        _show('info', text, button_text, on_click, duration)

    @classmethod
    def show_undo(cls, text, on_undo, on_action=None, subtitle=None, fragment=None):
        done = []

        def undo():
            done.append(True)
            on_undo()

        def finish():
            if not done and on_action:
                on_action()
        _show('info', '%s\n%s' % (text, subtitle) if subtitle else text, 'undo', undo, 5000)
        yoru.run_ui(finish, 5200)

    @classmethod
    def show_copied_to_clipboard(cls, message=None, fragment=None):
        _show('copied', message or '')

    @classmethod
    def show_link_copied(cls, is_private_link_info=False, fragment=None):
        _show('copied', '')

    @classmethod
    def show_file_saved_to_gallery(cls, is_video=False, amount=1, fragment=None):
        _show('saved', '')

    @classmethod
    def show_file_saved_to_downloads(cls, file_type_enum_name='UNKNOWN', amount=1, fragment=None):
        _show('saved', '')

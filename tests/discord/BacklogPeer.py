"""No network access is expected for the in-process event backlog test."""


def Handler(Fixture, Peer):
    class Backlog(Fixture.Handler):
        def do_GET(self):
            raise AssertionError('Unexpected network request')

        do_POST = do_GET

    return Backlog

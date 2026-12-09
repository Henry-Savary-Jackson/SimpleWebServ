import { useContext } from "react"
import { Button } from "react-bootstrap"
import useFileModal from "../../hooks/useFileModal"


export default function addFileButton({path}) {
    const {showModal} = useFileModal()

    return <Button variant="Success" onClick={(e) => {
        showModal(path, )
        e.stopPropagation()
    }}>+</Button>

}
